// Copyright (c) 2026 The Elitecoin developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef ELITECOIN_QT_MININGPAGE_H
#define ELITECOIN_QT_MININGPAGE_H

#include <QWidget>
#include <QElapsedTimer>
#include <QString>

#include <atomic>
#include <cstdint>
#include <thread>

class ClientModel;
class WalletModel;
class QLabel;
class QComboBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTimer;

class MiningPage final : public QWidget
{
    Q_OBJECT

public:
    explicit MiningPage(QWidget* parent = nullptr);
    ~MiningPage() override;

    void setClientModel(ClientModel* model);
    void setWalletModel(WalletModel* model);

private Q_SLOTS:
    void refresh();
    void startMining();
    void stopMining();
    void generateRewardAddress();

private:
    void setMiningUiState(bool mining);

    ClientModel* m_client_model{nullptr};
    WalletModel* m_wallet_model{nullptr};
    QTimer* m_refresh_timer{nullptr};
    QLabel* m_status{nullptr};
    QLabel* m_height{nullptr};
    QLabel* m_difficulty{nullptr};
    QLabel* m_network_hashrate{nullptr};
    QLabel* m_mempool{nullptr};
    QLabel* m_backend_notice{nullptr};
    QLabel* m_local_status{nullptr};
    QLabel* m_session_duration{nullptr};
    QLabel* m_local_hashrate{nullptr};
    QSpinBox* m_threads{nullptr};
    QComboBox* m_preset{nullptr};
    QLineEdit* m_address{nullptr};
    QPushButton* m_generate_address_button{nullptr};
    QPushButton* m_start_button{nullptr};
    QPushButton* m_stop_button{nullptr};
    QString m_session_id;
    std::atomic<bool> m_stop_requested{false};
    QElapsedTimer m_session_timer;
    QElapsedTimer m_last_hash_sample_time;
    uint64_t m_last_hash_sample{0};
    std::thread m_mining_thread;
};

#endif // ELITECOIN_QT_MININGPAGE_H
