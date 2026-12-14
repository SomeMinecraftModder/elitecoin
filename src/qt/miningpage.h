// Copyright (c) 2026 The Elitecoin developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.
#ifndef ELITECOIN_QT_MININGPAGE_H
#define ELITECOIN_QT_MININGPAGE_H
#include <QWidget>
class ClientModel;
class QLabel;
class QTimer;
class MiningPage final : public QWidget
{
    Q_OBJECT
public:
    explicit MiningPage(QWidget* parent = nullptr);
    void setClientModel(ClientModel* model);
private Q_SLOTS:
    void refresh();
private:
    ClientModel* m_client_model{nullptr};
    QTimer* m_refresh_timer{nullptr};
    QLabel* m_status{nullptr};
    QLabel* m_height{nullptr};
    QLabel* m_difficulty{nullptr};
    QLabel* m_network_hashrate{nullptr};
    QLabel* m_mempool{nullptr};
    QLabel* m_backend_notice{nullptr};
};
#endif // ELITECOIN_QT_MININGPAGE_H
