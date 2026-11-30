/*
 * Copyright (C) 2026 - Jakub Mendyka <jkmendyka@gmail.com>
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

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDebug>

#include "internetservice.h"
#include "common.h"

InternetPsmChrc::InternetPsmChrc(QDBusConnection bus, int index, Service *service) : Characteristic(bus, index, INTERNET_PSM_UUID, {"encrypt-authenticated-read", "encrypt-authenticated-notify"}, service), m_value(2, 0)
{
    QDBusConnection system = QDBusConnection::systemBus();

    connect(this, SIGNAL(valueChanged()), this, SLOT(emitPropertiesChanged()));
    system.connect(PHONELINK_SERVICE_NAME, PHONELINK_PATH, DBUS_PROPERTIES_IFACE, "PropertiesChanged",
                   this, SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    QDBusServiceWatcher *watcher = new QDBusServiceWatcher(PHONELINK_SERVICE_NAME, system, QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration, this);
    connect(watcher, SIGNAL(serviceRegistered(QString)), this, SLOT(update()));
    connect(watcher, SIGNAL(serviceUnregistered(QString)), this, SLOT(clear()));
    update();
}

void InternetPsmChrc::update()
{
    QDBusMessage get = QDBusMessage::createMethodCall(PHONELINK_SERVICE_NAME, PHONELINK_PATH, DBUS_PROPERTIES_IFACE, "Get");
    get << PHONELINK_MAIN_IFACE << "Psm";
    get.setAutoStartService(false);

    QDBusPendingCallWatcher *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(get), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        QDBusPendingReply<QDBusVariant> reply = *call;
        if (reply.isValid())
            setPsm(reply.value().variant().toUInt());
        call->deleteLater();
    });
}

void InternetPsmChrc::clear()
{
    setPsm(0);
}

void InternetPsmChrc::onPropertiesChanged(QString interface, QVariantMap changed, QStringList)
{
    if (interface == PHONELINK_MAIN_IFACE && changed.contains("Psm"))
        setPsm(changed["Psm"].toUInt());
}

void InternetPsmChrc::setPsm(quint16 psm)
{
    QByteArray value(2, 0);
    value[0] = psm & 0xff;
    value[1] = psm >> 8;
    if (value == m_value)
        return;
    m_value = value;
    emit valueChanged();
}

void InternetPsmChrc::emitPropertiesChanged()
{
    QDBusMessage message = QDBusMessage::createSignal(getPath().path(), DBUS_PROPERTIES_IFACE, "PropertiesChanged");

    QVariantMap changedProperties;
    changedProperties[QStringLiteral("Value")] = QVariant(m_value);

    QList<QVariant> arguments;
    arguments << QVariant(GATT_CHRC_IFACE) << QVariant(changedProperties) << QVariant(QStringList());
    message.setArguments(arguments);

    if (!QDBusConnection::systemBus().send(message))
        qDebug() << "Failed to send DBus property notification signal";
}

InternetService::InternetService(int index, QDBusConnection bus, QObject *parent) : Service(bus, index, INTERNET_UUID, parent)
{
    addCharacteristic(new InternetPsmChrc(bus, 0, this));
}
