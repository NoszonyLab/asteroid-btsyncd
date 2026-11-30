/*
 * Copyright (C) 2016 - Florent Revest <revestflo@gmail.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include <MDConfItem>
#include <QHash>

#include <limits.h>

#include "weatherservice.h"
#include "characteristic.h"
#include "common.h"
#include <time.h>

int getQByteArrayInt(QByteArray arr, int index) {
    return (((unsigned char) arr[index * 2]) << 8) | ((unsigned char) arr[index * 2 + 1]);
}

class WeatherCityChrc : public Characteristic
{
public:
    WeatherCityChrc(QDBusConnection bus, int index, Service *service) : Characteristic(bus, index, WEAT_CITY_UUID, {"encrypt-authenticated-write","encrypt-authenticated-notify"}, service) {}

public slots:
    void WriteValue(QByteArray value, QVariantMap)
    {
        MDConfItem("/org/asteroidos/weather/city-name").set(QString::fromUtf8(value));
    }
};

class WeatherIdsChrc : public Characteristic
{
public:
    WeatherIdsChrc(QDBusConnection bus, int index, Service *service) : Characteristic(bus, index, WEAT_IDS_UUID, {"encrypt-authenticated-write"}, service) {}

public slots:
    void WriteValue(QByteArray value, QVariantMap)
    {
        if (!hasMinLength(value, 10)) // 5 days * 2 bytes
            return;
        for(int i = 0; i < 5; i++)
            MDConfItem(QString("/org/asteroidos/weather/day%1/id").arg(i)).set(getQByteArrayInt(value, i));

        MDConfItem("/org/asteroidos/weather/timestamp-day0").set((int)time(NULL));
    }
};

class WeatherMinTempsChrc : public Characteristic
{
public:
    WeatherMinTempsChrc(QDBusConnection bus, int index, Service *service) : Characteristic(bus, index, WEAT_MINT_UUID, {"encrypt-authenticated-write"}, service) {}

public slots:
    void WriteValue(QByteArray value, QVariantMap)
    {
        if (!hasMinLength(value, 10)) // 5 days * 2 bytes
            return;
        for(int i = 0; i < 5; i++)
            MDConfItem(QString("/org/asteroidos/weather/day%1/min-temp").arg(i)).set(getQByteArrayInt(value, i));
    }
};

class WeatherMaxTempsChrc : public Characteristic
{
public:
    WeatherMaxTempsChrc(QDBusConnection bus, int index, Service *service) : Characteristic(bus, index, WEAT_MAXT_UUID, {"encrypt-authenticated-write"}, service) {}

public slots:
    void WriteValue(QByteArray value, QVariantMap)
    {
        if (!hasMinLength(value, 10)) // 5 days * 2 bytes
            return;
        for(int i = 0; i < 5; i++)
            MDConfItem(QString("/org/asteroidos/weather/day%1/max-temp").arg(i)).set(getQByteArrayInt(value, i));
    }
};

// Current weather and 3-hour steps, big endian. Values of this version may
// become longer; what follows the known fields is ignored.
//   now:  version u8, is-day u8, timestamp u32, id u16, temp u16, feels-like u16, uv u16
//   step: version u8, index u8, is-day u8, timestamp u32, id u16, temp u16, feels-like u16
// Temperatures are in 0.1 K, uv in 0.1. What is absent or out of range is stored as -1.
static const int WEATHER_VERSION = 1;
static const int NOW_SIZE = 14;
static const int STEP_SIZE = 13;
static const int STEP_COUNT = 8;

static int getByte(const QByteArray &arr, int offset)
{
    return (unsigned char) arr[offset];
}

static int getShort(const QByteArray &arr, int offset, int min, int max)
{
    int value = getByte(arr, offset) << 8 | getByte(arr, offset + 1);
    return value >= min && value <= max ? value : -1;
}

static int getTimestamp(const QByteArray &arr, int offset)
{
    quint32 value = 0;
    for (int i = 0; i < 4; i++)
        value = value << 8 | (quint32) getByte(arr, offset + i);
    return value > 0 && value <= INT_MAX ? (int) value : -1;
}

static int getId(const QByteArray &arr, int offset)
{
    return getShort(arr, offset, 200, 999);
}

static int getTemp(const QByteArray &arr, int offset)
{
    return getShort(arr, offset, 1500, 3500); // -123 to 77 degrees Celsius
}

static int getIsDay(const QByteArray &arr, int offset)
{
    int value = getByte(arr, offset);
    return value <= 1 ? value : -1;
}

// Writes a key only if it changes; a step changes every three hours, but is sent every half an hour.
// Both what was written last and what is stored have to be equal: the stored value can be older than
// a write that is still on its way.
static void store(const QString &key, int value)
{
    static QHash<QString, int> written;
    MDConfItem item("/org/asteroidos/weather/" + key);
    auto last = written.constFind(key);
    bool same = last == written.constEnd() || *last == value;
    QVariant stored = item.value();
    if (same && stored.userType() == QMetaType::Int && stored.toInt() == value)
        return;
    item.set(value);
    written.insert(key, value);
}

class WeatherNowChrc : public Characteristic
{
public:
    WeatherNowChrc(QDBusConnection bus, int index, Service *service) : Characteristic(bus, index, WEAT_NOW_UUID, {"encrypt-authenticated-write"}, service) {}

public slots:
    void WriteValue(QByteArray value, QVariantMap)
    {
        if (!hasMinLength(value, NOW_SIZE) || getByte(value, 0) != WEATHER_VERSION)
            return;
        int timestamp = getTimestamp(value, 2);
        if (timestamp < 0)
            return;
        store("now/is-day", getIsDay(value, 1));
        store("now/id", getId(value, 6));
        store("now/temp", getTemp(value, 8));
        store("now/feels-like", getTemp(value, 10));
        store("now/uv", getShort(value, 12, 0, 300));
        store("now/timestamp", timestamp); // last: never a new time with old values
    }
};

class WeatherHoursChrc : public Characteristic
{
public:
    WeatherHoursChrc(QDBusConnection bus, int index, Service *service) : Characteristic(bus, index, WEAT_HOURS_UUID, {"encrypt-authenticated-write"}, service) {}

public slots:
    void WriteValue(QByteArray value, QVariantMap)
    {
        if (!hasMinLength(value, STEP_SIZE) || getByte(value, 0) != WEATHER_VERSION || getByte(value, 1) >= STEP_COUNT)
            return;
        QString step = QString("hour%1/").arg(getByte(value, 1));
        int timestamp = getTimestamp(value, 3);
        bool there = timestamp >= 0;
        store(step + "is-day", there ? getIsDay(value, 2) : -1);
        store(step + "id", there ? getId(value, 7) : -1);
        store(step + "temp", there ? getTemp(value, 9) : -1);
        store(step + "feels-like", there ? getTemp(value, 11) : -1);
        store(step + "timestamp", timestamp); // last: never a new time with old values
    }
};

WeatherService::WeatherService(int index, QDBusConnection bus, QObject *parent) : Service(bus, index, WEATHER_UUID, parent)
{
    addCharacteristic(new WeatherCityChrc(bus, 0, this));
    addCharacteristic(new WeatherIdsChrc(bus, 1, this));
    addCharacteristic(new WeatherMaxTempsChrc(bus, 2, this));
    addCharacteristic(new WeatherMinTempsChrc(bus, 3, this));
    addCharacteristic(new WeatherNowChrc(bus, 4, this));
    addCharacteristic(new WeatherHoursChrc(bus, 5, this));
}
