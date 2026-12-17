// Copyright (c) 2026 The Elitecoin developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <qt/miningpage.h>

#include <qt/addresstablemodel.h>
#include <qt/clientmodel.h>
#include <qt/walletmodel.h>

#include <interfaces/node.h>
#include <univalue.h>

#include <QFont>
#include <QElapsedTimer>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPushButton>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QTimer>
#include <QThread>
#include <QUuid>
#include <QVBoxLayout>

#include <cstdint>
#include <exception>
#include <limits>
#include <string>

static QString formatMiningDuration(qint64 milliseconds)
{
    const qint64 total_seconds = milliseconds / 1000;
    const qint64 hours = total_seconds / 3600;
    const qint64 minutes = (total_seconds % 3600) / 60;
    const qint64 seconds = total_seconds % 60;
    return QStringLiteral("%1:%2:%3")
        .arg(hours, 2, 10, QLatin1Char('0'))
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'));
}

MiningPage::MiningPage(QWidget* parent)
    : QWidget(parent),
      m_refresh_timer(new QTimer(this)),
      m_status(new QLabel(tr("Waiting for node…"), this)),
      m_height(new QLabel(tr("—"), this)),
      m_difficulty(new QLabel(tr("—"), this)),
      m_network_hashrate(new QLabel(tr("—"), this)),
      m_mempool(new QLabel(tr("—"), this)),
      m_backend_notice(new QLabel(this)),
      m_local_status(new QLabel(tr("Mining is stopped."), this)),
      m_session_duration(new QLabel(tr("Not started"), this)),
      m_local_hashrate(new QLabel(tr("—"), this)),
      m_threads(new QSpinBox(this)),
      m_preset(new QComboBox(this)),
      m_address(new QLineEdit(this)),
      m_generate_address_button(new QPushButton(tr("Generate wallet address"), this)),
      m_start_button(new QPushButton(tr("Start mining"), this)),
      m_stop_button(new QPushButton(tr("Stop mining"), this))
{
    auto* layout = new QVBoxLayout(this);
    auto* heading = new QLabel(tr("ELITE Mining"), this);
    QFont heading_font = heading->font();
    heading_font.setPointSize(heading_font.pointSize() + 5);
    heading_font.setBold(true);
    heading->setFont(heading_font);
    layout->addWidget(heading);

    auto* description = new QLabel(tr("Continuously mine ELITE blocks using the node's consensus Yespower proof-of-work implementation. Mining runs locally; no pool is required."), this);
    description->setWordWrap(true);
    layout->addWidget(description);

    auto* stats_box = new QGroupBox(tr("Network status"), this);
    auto* stats = new QFormLayout(stats_box);
    stats->addRow(tr("Node status"), m_status);
    stats->addRow(tr("Current height"), m_height);
    stats->addRow(tr("Difficulty"), m_difficulty);
    stats->addRow(tr("Estimated network hashrate"), m_network_hashrate);
    stats->addRow(tr("Mempool transactions"), m_mempool);
    layout->addWidget(stats_box);

    auto* mining_box = new QGroupBox(tr("Mining controls"), this);
    auto* mining_layout = new QFormLayout(mining_box);

    m_address->setPlaceholderText(tr("ELITE address for block rewards"));
    m_address->setToolTip(tr("The address that receives mined block rewards. Use an address belonging to this wallet."));
    auto* address_row = new QHBoxLayout();
    address_row->addWidget(m_address);
    address_row->addWidget(m_generate_address_button);
    mining_layout->addRow(tr("Reward address"), address_row);

    auto* buttons = new QHBoxLayout();
    buttons->addWidget(m_start_button);
    buttons->addWidget(m_stop_button);
    mining_layout->addRow(buttons);
    m_stop_button->setEnabled(false);
    mining_layout->addRow(tr("Miner status"), m_local_status);
    mining_layout->addRow(tr("Session duration"), m_session_duration);
    mining_layout->addRow(tr("Computer hashrate"), m_local_hashrate);
    m_threads->setRange(0, 64);
    m_threads->setSpecialValueText(tr("Auto (%1 threads)").arg(QThread::idealThreadCount()));
    m_threads->setValue(0);
    m_threads->setToolTip(tr("Number of CPU mining workers. 0 automatically uses all logical processors."));
    mining_layout->addRow(tr("CPU mining threads (0 = auto)"), m_threads);

    m_preset->addItem(tr("Eco"));
    m_preset->addItem(tr("Balanced"));
    m_preset->addItem(tr("Maximum performance"));
    m_preset->addItem(tr("Custom"));
    m_preset->setCurrentIndex(1);
    m_preset->setToolTip(tr("Eco uses one worker, Balanced uses about half your logical processors, and Maximum performance uses up to 64 workers."));
    mining_layout->addRow(tr("Mining preset"), m_preset);

    connect(m_preset, &QComboBox::currentTextChanged, this, [this](const QString& preset_name) {
        const int available = qBound(1, QThread::idealThreadCount(), 64);
        int threads = m_threads->value();
        if (preset_name == tr("Eco")) threads = 1;
        else if (preset_name == tr("Balanced")) threads = qMax(1, available / 2);
        else if (preset_name == tr("Maximum performance")) threads = available;
        else return;

        // Preset changes should not be mistaken for a manual thread-count edit.
        const QSignalBlocker blocker(m_threads);
        m_threads->setValue(threads);
    });
    connect(m_threads, qOverload<int>(&QSpinBox::valueChanged), this, [this](int) {
        if (m_preset->currentIndex() != 3) m_preset->setCurrentIndex(3);
    });
    {
        const QSignalBlocker blocker(m_threads);
        m_threads->setValue(qMax(1, qBound(1, QThread::idealThreadCount(), 64) / 2));
    }

    m_backend_notice->setWordWrap(true);
    m_backend_notice->setText(tr("Mining runs continuously until you press Stop. Stop requests cancellation inside the Yespower nonce-search loop. Closing the page or detaching the node also requests cancellation before waiting for the worker to exit."));
    mining_layout->addRow(m_backend_notice);
    layout->addWidget(mining_box);
    layout->addStretch();

    connect(m_start_button, &QPushButton::clicked, this, &MiningPage::startMining);
    connect(m_stop_button, &QPushButton::clicked, this, &MiningPage::stopMining);
    connect(m_generate_address_button, &QPushButton::clicked, this, &MiningPage::generateRewardAddress);
    connect(m_refresh_timer, &QTimer::timeout, this, &MiningPage::refresh);
    m_refresh_timer->start(1000);
}

MiningPage::~MiningPage()
{
    // Stop callbacks before waiting for the worker. The worker owns no UI
    // resources and is joined before this QObject can be destroyed.
    m_refresh_timer->stop();
    if (m_mining_thread.joinable()) {
        stopMining();
        m_mining_thread.join();
    }
}

void MiningPage::setClientModel(ClientModel* model)
{
    // Request cancellation while the old node is still alive, then join before
    // replacing or detaching the ClientModel used by the worker.
    if (model != m_client_model && m_mining_thread.joinable()) {
        stopMining();
        m_mining_thread.join();
        setMiningUiState(false);
    }
    m_client_model = model;
    refresh();
}

void MiningPage::setWalletModel(WalletModel* model)
{
    m_wallet_model = model;
    m_generate_address_button->setEnabled(model != nullptr);
}

void MiningPage::generateRewardAddress()
{
    if (!m_wallet_model) {
        m_local_status->setText(tr("Wallet is unavailable."));
        return;
    }

    const QString address = m_wallet_model->getAddressTableModel()->addRow(
        AddressTableModel::Receive, tr("Mining reward"), QString(),
        m_wallet_model->wallet().getDefaultAddressType());
    if (address.isEmpty()) {
        m_local_status->setText(tr("Could not generate a reward address. Unlock the wallet and try again."));
        return;
    }
    m_address->setText(address);
    m_local_status->setText(tr("New wallet reward address generated."));
}

void MiningPage::setMiningUiState(bool mining)
{
    m_start_button->setEnabled(!mining);
    m_stop_button->setEnabled(mining);
    m_address->setEnabled(!mining);
    m_generate_address_button->setEnabled(!mining && m_wallet_model != nullptr);
    m_threads->setEnabled(!mining);
    m_preset->setEnabled(!mining);
}

void MiningPage::startMining()
{
    if (!m_client_model || !m_wallet_model) {
        m_local_status->setText(tr("Wallet or node is unavailable."));
        return;
    }

    const QString address = m_address->text().trimmed();
    if (!m_wallet_model->validateAddress(address)) {
        m_local_status->setText(tr("Enter a valid ELITE reward address."));
        return;
    }

    if (m_mining_thread.joinable()) {
        m_mining_thread.join();
    }

    interfaces::Node* node = &m_client_model->node();
    const std::string reward_address = address.toStdString();
    m_session_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const std::string session_id = m_session_id.toStdString();
    const int mining_threads = m_threads->value();
    m_stop_requested.store(false, std::memory_order_relaxed);
    setMiningUiState(true);
    m_local_status->setText(tr("Mining continuously with Yespower…"));
    m_session_timer.start();
    m_session_duration->setText(formatMiningDuration(0));
    m_last_hash_sample = 0;
    m_last_hash_sample_time.start();
    m_local_hashrate->setText(tr("Measuring…"));

    // The RPC checks this session's cancellation flag on every nonce attempt.
    // The worker is joined before its node or page can be detached/destroyed.
    m_mining_thread = std::thread([this, node, reward_address, session_id, mining_threads] {
        QString final_status;
        try {
            UniValue params(UniValue::VARR);
            params.push_back(std::numeric_limits<int>::max());
            params.push_back(reward_address);
            params.push_back(std::numeric_limits<uint64_t>::max());
            params.push_back(session_id);
            params.push_back(mining_threads);
            const UniValue result = node->executeRpc("generatetoaddress", params, "");
            const int blocks_found = result.isArray() ? static_cast<int>(result.size()) : 0;
            final_status = m_stop_requested.load(std::memory_order_relaxed)
                ? tr("Mining stopped. %1 block(s) found in this session.").arg(blocks_found)
                : tr("Mining session finished. %1 block(s) found.").arg(blocks_found);
        } catch (const std::exception& e) {
            final_status = tr("Mining RPC error: %1").arg(QString::fromLocal8Bit(e.what()));
        }
        QMetaObject::invokeMethod(this, [this, final_status] {
            if (m_mining_thread.joinable()) m_mining_thread.join();
            m_session_id.clear();
            if (m_session_timer.isValid()) {
                m_session_duration->setText(formatMiningDuration(m_session_timer.elapsed()));
                m_session_timer.invalidate();
            }
            setMiningUiState(false);
            m_local_status->setText(final_status);
            refresh();
        }, Qt::QueuedConnection);
    });
}

void MiningPage::stopMining()
{
    if (!m_mining_thread.joinable() || m_session_id.isEmpty() || !m_client_model) {
        return;
    }

    try {
        UniValue params(UniValue::VARR);
        params.push_back(m_session_id.toStdString());
        const UniValue result = m_client_model->node().executeRpc("stopgenerating", params, "");
        if (result.isBool() && result.get_bool()) {
            m_stop_requested.store(true, std::memory_order_relaxed);
            m_stop_button->setEnabled(false);
            m_local_status->setText(tr("Stopping miner…"));
        } else {
            m_local_status->setText(tr("Mining session is no longer active."));
        }
    } catch (const std::exception& e) {
        m_local_status->setText(tr("Could not stop mining: %1").arg(QString::fromLocal8Bit(e.what())));
    }
}

void MiningPage::refresh()
{
    if (m_session_timer.isValid() && m_mining_thread.joinable()) {
        m_session_duration->setText(formatMiningDuration(m_session_timer.elapsed()));
        try {
            UniValue mining_params(UniValue::VARR);
            const UniValue status = m_client_model->node().executeRpc("getminingstatus", mining_params, "");
            if (status.isObject() && status.exists("hashes")) {
                const uint64_t hashes = status["hashes"].getInt<uint64_t>();
                const qint64 elapsed_ms = m_last_hash_sample_time.restart();
                if (elapsed_ms > 0) {
                    const double rate = static_cast<double>(hashes - m_last_hash_sample) * 1000.0 / elapsed_ms;
                    const double scaled = rate >= 1e6 ? rate / 1e6 : rate >= 1e3 ? rate / 1e3 : rate;
                    const QString units = rate >= 1e6 ? tr(" MH/s") : rate >= 1e3 ? tr(" kH/s") : tr(" H/s");
                    m_local_hashrate->setText(QString::number(scaled, 'f', 2) + units);
                }
                m_last_hash_sample = hashes;
            }
        } catch (const std::exception&) {
            m_local_hashrate->setText(tr("Unavailable"));
        }
    }

    if (!m_client_model) {
        m_status->setText(tr("Node unavailable"));
        return;
    }

    try {
        UniValue params(UniValue::VARR);
        const UniValue info = m_client_model->node().executeRpc("getmininginfo", params, "");
        const UniValue blockchain = m_client_model->node().executeRpc("getblockchaininfo", params, "");
        m_status->setText(tr("Connected"));

        if (blockchain.exists("blocks")) {
            m_height->setText(QString::number(blockchain["blocks"].getInt<int>()));
        }
        if (info.exists("difficulty")) {
            m_difficulty->setText(QString::fromStdString(info["difficulty"].write()));
        }
        if (info.exists("networkhashps")) {
            const double hashes = info["networkhashps"].get_real();
            const double scaled = hashes >= 1e9 ? hashes / 1e9 : hashes >= 1e6 ? hashes / 1e6 : hashes >= 1e3 ? hashes / 1e3 : hashes;
            const QString units = hashes >= 1e9 ? tr(" GH/s") : hashes >= 1e6 ? tr(" MH/s") : hashes >= 1e3 ? tr(" kH/s") : tr(" H/s");
            m_network_hashrate->setText(QString::number(scaled, 'f', 2) + units);
        }
        if (info.exists("pooledtx")) {
            m_mempool->setText(QString::number(info["pooledtx"].getInt<int>()));
        }
    } catch (const std::exception& e) {
        m_status->setText(tr("RPC error"));
        m_backend_notice->setText(tr("Could not read mining statistics from the node: %1").arg(QString::fromLocal8Bit(e.what())));
    }
}
