/*
    Copyright 2019 Benjamin Vedder	benjamin@vedder.se

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef TCPCLIENTMULTI_H
#define TCPCLIENTMULTI_H

#include <QObject>
#include <QTcpSocket>
#include <QElapsedTimer>
#include "packetinterface.h"

class TcpClientMulti : public QObject
{
    Q_OBJECT
public:
    explicit TcpClientMulti(QObject *parent = nullptr);
    ~TcpClientMulti();

    void addConnection(QString ip, int port);
    bool isAnyConnected();
    QString connectedIp();  // adressen till första anslutna maskinen, annars tom
    void disconnectAll();
    void sendAll(QByteArray data);
    int reconnectStale(int ms);   // M8: antal anslutningar som kastades och ansluts om
    qint64 maxMsSinceRx();        // M8: längsta tystnad bland anslutna, -1 = ingen ansluten

signals:
    void stateChanged(QString msg, QString ip, bool isError);
    void packetRx(QByteArray data);

public slots:

private:
    class TcpConn : public QObject {
    public:
        TcpConn(QString ip, int port, TcpClientMulti *client) : QObject(client) {
            socket.abort();
            attempedip=ip;
            mPort = port;
            mClient = client;
            socket.connectToHost(ip, port);

            connect(&socket, &QTcpSocket::readyRead, [this]() {
                mLastRx.restart();
                while (socket.bytesAvailable() > 0) {
                    QByteArray data = socket.readAll();
                    packet.processData(data);
                }
            });

            connect(&socket, &QTcpSocket::connected, [this,client]() {
                // Stäng av Nagle: annars håller TCP små spakkommandon tills förra
                // paketet kvitterats, och över 4G (300-500 ms) kom "släpp" en sekund för sent.
                socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
                mLastRx.restart();
                emit client->stateChanged("TCP Connected", attempedip, false);
            });

            discConn = connect(&socket, &QTcpSocket::disconnected, [this,client]() {
                emit client->stateChanged("TCP Disconnected", attempedip,  false);
            });


    #if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
            connect(&socket, &QTcpSocket::errorOccurred,
                    [this, client](QAbstractSocket::SocketError e) {
                        (void)e;
/*
                        QHostAddress peerIp = socket.peerAddress();
                        QString ip=peerIp.toString();
                        if (!ip)
                            {
                            ip=attempedip;
                            }
*/
                        QString errorStr = socket.errorString();
                        socket.close();
                        emit client->stateChanged(QString("TCP Error: %1").arg(errorStr), attempedip, true);
                    });
   #else
            connect(&socket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
                    [this,client](QAbstractSocket::SocketError e) {
                (void)e;
                QString errorStr = socket.errorString();
                socket.close();
                emit client->stateChanged(QString("TCP Error: %1").arg(errorStr), attempedip, true);
            });
    #endif
            connect(&packet, &PacketInterface::packetReceived,
                    [client](quint8 id, CMD_PACKET cmd, const QByteArray &data) {
                (void)id;
                (void)cmd;
                emit client->packetRx(data);
            });

            connect(&packet, &PacketInterface::dataToSend, [this](QByteArray &data) {
                    socket.write(data);
            });
        }

        ~TcpConn() {
            disconnect(discConn);
        }

        void sendData(QByteArray data) {
            socket.write(data);
        }

        bool isTcpConnected() {
            return socket.isOpen();
        }

        // Granskningen 2026-11-24 M8: en halvdöd TCP-anslutning (4G borta utan att någon
        // sida stänger) ser öppen ut i ~15 min, och spakkommandon samlas i bufferten och kommer
        // fram i en klump när länken återvänder. Har inget kommit på ms millisekunder: kasta
        // anslutningen (och bufferten) och anslut på nytt.
        bool reconnectIfStale(int ms) {
            if (socket.state() != QAbstractSocket::ConnectedState || !mLastRx.isValid() ||
                    mLastRx.elapsed() <= ms) {
                return false;
            }
            const qint64 tyst = mLastRx.elapsed();
            mLastRx.invalidate();
            socket.abort();
            emit mClient->stateChanged(QString("TCP: inget från bilen på %1 s, ansluter om").arg(tyst / 1000.0, 0, 'f', 1),
                                       attempedip, false);
            socket.connectToHost(attempedip, mPort);
            return true;
        }

        // Ms sedan något kom från bilen, -1 = inte ansluten/okänt.
        qint64 msSinceRx() const {
            if (socket.state() != QAbstractSocket::ConnectedState || !mLastRx.isValid()) {
                return -1;
            }
            return mLastRx.elapsed();
        }

        QString ip() const {
            return attempedip;
        }

    private:
        QTcpSocket socket;
        PacketInterface packet;
        QMetaObject::Connection discConn;
        QString attempedip;
        int mPort = 0;
        TcpClientMulti *mClient = nullptr;
        QElapsedTimer mLastRx;
    };

    QVector<TcpConn*> mTcpConns;

};

#endif // TCPCLIENTMULTI_H
