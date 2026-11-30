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

#ifndef INTERNETSERVICE_H
#define INTERNETSERVICE_H

#include <QObject>
#include <QDBusVariant>

#include "service.h"
#include "characteristic.h"

/* The L2CAP channel on which phone-linkd waits for the phone's internet
 * connection: two bytes, little endian, 0 when there is none */
class InternetPsmChrc : public Characteristic
{
    Q_OBJECT
    Q_PROPERTY(QByteArray Value READ getValue NOTIFY valueChanged)
public:
    InternetPsmChrc(QDBusConnection bus, int index, Service *service);

public slots:
    QByteArray ReadValue(QVariantMap)
    {
        return m_value;
    }

    void StartNotify() {}
    void StopNotify() {}

private slots:
    void emitPropertiesChanged();
    void onPropertiesChanged(QString interface, QVariantMap changed, QStringList invalidated);
    void update();
    void clear();

signals:
    void valueChanged();

private:
    QByteArray m_value;

    QByteArray getValue()
    {
        return m_value;
    }
    void setPsm(quint16 psm);
};

class InternetService : public Service
{
    Q_OBJECT
public:
    explicit InternetService(int index, QDBusConnection bus, QObject *parent = 0);
};

#endif // INTERNETSERVICE_H
