// Copyright (c) 2026 The Elitecoin developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.
#include <qt/miningpage.h>
#include <qt/clientmodel.h>
#include <interfaces/node.h>
#include <univalue.h>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>
#include <exception>

MiningPage::MiningPage(QWidget* parent)
    : QWidget(parent),
      m_refresh_timer(new QTimer(this)),
      m_status(new QLabel(tr("Waiting for node…"), this)),
      m_height(new QLabel(tr("—"), this)),
      m_difficulty(new QLabel(tr("—"), this)),
      m_network_hashrate(new QLabel(tr("—"), this)),
      m_mempool(new QLabel(tr("—"), this)),
      m_backend_notice(new QLabel(this))
{
    auto* layout = new QVBoxLayout(this);
    auto* heading = new QLabel(tr("ELITE Mining"), this);
    QFont heading_font = heading->font();
    heading_font.setPointSize(heading_font.pointSize() + 5);
    heading_font.setBold(true);
    heading->setFont(heading_font);
    layout->addWidget(heading);
    auto* description = new QLabel(tr("Monitor the Elite network and proof-of-work conditions from your wallet."), this);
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
    auto* mining_layout = new QVBoxLayout(mining_box);
    m_backend_notice->setWordWrap(true);
    m_backend_notice->setText(tr("This page currently monitors network mining statistics. A local Yespower mining worker is not yet exposed by the node, so mining cannot be started or stopped here. No mining is running from this page."));
    mining_layout->addWidget(m_backend_notice);
    layout->addWidget(mining_box);
    layout->addStretch();
    connect(m_refresh_timer, &QTimer::timeout, this, &MiningPage::refresh);
    m_refresh_timer->start(5000);
}

void MiningPage::setClientModel(ClientModel* model)
{
    m_client_model = model;
    refresh();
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
        if (blockchain.exists("blocks")) m_height->setText(QString::number(blockchain["blocks"].getInt<int>()));
        if (info.exists("difficulty")) m_difficulty->setText(QString::fromStdString(info["difficulty"].write()));
        if (info.exists("networkhashps")) {
            const double hashes = info["networkhashps"].get_real();
            const double scaled = hashes >= 1e9 ? hashes / 1e9 : hashes >= 1e6 ? hashes / 1e6 : hashes >= 1e3 ? hashes / 1e3 : hashes;
            const QString units = hashes >= 1e9 ? tr(" GH/s") : hashes >= 1e6 ? tr(" MH/s") : hashes >= 1e3 ? tr(" kH/s") : tr(" H/s");
            m_network_hashrate->setText(QString::number(scaled, 'f', 2) + units);
        }
        if (info.exists("pooledtx")) m_mempool->setText(QString::number(info["pooledtx"].getInt<int>()));
    } catch (const std::exception& e) {
        m_status->setText(tr("RPC error"));
        m_backend_notice->setText(tr("Could not read mining statistics from the node: %1").arg(QString::fromLocal8Bit(e.what())));
    }
}
