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
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <exception>
#include <string>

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
      m_address(new QLineEdit(this)),
      m_generate_address_button(new QPushButton(tr("Generate wallet address"), this)),
      m_max_tries(new QSpinBox(this)),
      m_start_button(new QPushButton(tr("Start mining"), this)),
      m_stop_button(new QPushButton(tr("Stop"), this))
{
    auto* layout = new QVBoxLayout(this);
    auto* heading = new QLabel(tr("ELITE Mining"), this);
    QFont heading_font = heading->font();
    heading_font.setPointSize(heading_font.pointSize() + 5);
    heading_font.setBold(true);
    heading->setFont(heading_font);
    layout->addWidget(heading);

    auto* description = new QLabel(tr("Mine ELITE using the node's built-in generatetoaddress RPC and its consensus Yespower proof-of-work implementation."), this);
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
    m_address->setToolTip(tr("The address passed to generatetoaddress. Use an address belonging to this wallet."));
    auto* address_row = new QHBoxLayout();
    address_row->addWidget(m_address);
    address_row->addWidget(m_generate_address_button);
    mining_layout->addRow(tr("Reward address"), address_row);

    m_max_tries->setRange(1000, 1000000);
    m_max_tries->setSingleStep(10000);
    m_max_tries->setValue(50000);
    m_max_tries->setToolTip(tr("Maximum nonce attempts per RPC request. Smaller batches make Stop more responsive."));
    mining_layout->addRow(tr("Attempts per batch"), m_max_tries);

    auto* buttons = new QHBoxLayout();
    buttons->addWidget(m_start_button);
    buttons->addWidget(m_stop_button);
    mining_layout->addRow(buttons);
    mining_layout->addRow(tr("Miner status"), m_local_status);

    m_backend_notice->setWordWrap(true);
    m_backend_notice->setText(tr("Mining uses generatetoaddress in repeated bounded batches. Stop takes effect after the current RPC batch completes."));
    mining_layout->addRow(m_backend_notice);
    layout->addWidget(mining_box);
    layout->addStretch();

    m_stop_button->setEnabled(false);
    connect(m_start_button, &QPushButton::clicked, this, &MiningPage::startMining);
    connect(m_generate_address_button, &QPushButton::clicked, this, &MiningPage::generateRewardAddress);
    connect(m_stop_button, &QPushButton::clicked, this, &MiningPage::stopMining);
    connect(m_refresh_timer, &QTimer::timeout, this, &MiningPage::refresh);
    m_refresh_timer->start(5000);
}

MiningPage::~MiningPage()
{
    m_stop_mining.store(true);
    if (m_mining_thread.joinable()) {
        m_mining_thread.join();
    }
}

void MiningPage::setClientModel(ClientModel* model)
{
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
    m_max_tries->setEnabled(!mining);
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

    const int max_tries = m_max_tries->value();
    interfaces::Node* node = &m_client_model->node();
    const std::string reward_address = address.toStdString();
    m_stop_mining.store(false);
    setMiningUiState(true);
    m_local_status->setText(tr("Starting Yespower miner…"));

    m_mining_thread = std::thread([this, node, reward_address, max_tries] {
        int blocks_found = 0;
        QString final_status = tr("Mining stopped.");
        while (!m_stop_mining.load()) {
            try {
                UniValue params(UniValue::VARR);
                params.push_back(1);
                params.push_back(reward_address);
                params.push_back(max_tries);

                const UniValue result = node->executeRpc("generatetoaddress", params, "");
                if (result.isArray() && result.size() > 0) {
                    ++blocks_found;
                    const QString status = tr("Found %1 block(s). Continuing to mine…").arg(blocks_found);
                    QMetaObject::invokeMethod(this, [this, status] {
                        m_local_status->setText(status);
                        refresh();
                    }, Qt::QueuedConnection);
                } else {
                    const QString status = tr("Searching… %1 block(s) found").arg(blocks_found);
                    QMetaObject::invokeMethod(this, [this, status] {
                        m_local_status->setText(status);
                    }, Qt::QueuedConnection);
                }
            } catch (const std::exception& e) {
                final_status = tr("Mining RPC error: %1").arg(QString::fromLocal8Bit(e.what()));
                break;
            }
        }

        if (m_stop_mining.load()) {
            final_status = tr("Mining stopped. %1 block(s) found.").arg(blocks_found);
        } else if (blocks_found > 0 && final_status == tr("Mining stopped.")) {
            final_status = tr("Mining finished. %1 block(s) found.").arg(blocks_found);
        }

        QMetaObject::invokeMethod(this, [this, final_status] {
            setMiningUiState(false);
            m_local_status->setText(final_status);
            refresh();
        }, Qt::QueuedConnection);
    });
}

void MiningPage::stopMining()
{
    m_stop_mining.store(true);
    m_local_status->setText(tr("Stopping after the current RPC batch…"));
    m_stop_button->setEnabled(false);
}

void MiningPage::refresh()
{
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
