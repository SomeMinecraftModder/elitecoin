// Copyright (c) 2011-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/overviewpage.h>
#include <qt/forms/ui_overviewpage.h>

#include <qt/bitcoinunits.h>
#include <qt/clientmodel.h>
#include <qt/guiconstants.h>
#include <qt/guiutil.h>
#include <qt/optionsmodel.h>
#include <qt/platformstyle.h>
#include <qt/transactionfilterproxy.h>
#include <qt/transactionoverviewwidget.h>
#include <qt/transactiontablemodel.h>
#include <qt/walletmodel.h>

#include <chainparams.h>
#include <interfaces/node.h>

#include <QAbstractItemDelegate>
#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QSettings>
#include <QStatusTipEvent>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdint>
#include <map>

#define DECORATION_SIZE 54
#define NUM_ITEMS 5

static QString walletBackupSettingsKey(const QString& wallet_name)
{
    const QByteArray digest = QCryptographicHash::hash(wallet_name.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QStringLiteral("WalletBackups/%1").arg(QString::fromLatin1(digest));
}

static QString formatNodeBytes(uint64_t bytes)
{
    const char* units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    return QStringLiteral("%1 %2").arg(value, 0, 'f', unit == 0 ? 0 : 2).arg(QString::fromLatin1(units[unit]));
}

class NodeCenterDialog final : public QDialog
{
public:
    explicit NodeCenterDialog(ClientModel* model, QWidget* parent)
        : QDialog(parent), m_model(model)
    {
        setWindowTitle(tr("Elitecoin Node Center"));
        setMinimumWidth(440);
        auto* layout = new QVBoxLayout(this);
        auto* heading = new QLabel(tr("Node and network health"), this);
        QFont font = heading->font();
        font.setBold(true);
        font.setPointSize(font.pointSize() + 2);
        heading->setFont(font);
        layout->addWidget(heading);

        auto* form = new QFormLayout();
        const auto add = [this, form](const QString& name, QLabel*& value) {
            value = new QLabel(tr("Loading…"), this);
            value->setTextInteractionFlags(Qt::TextSelectableByMouse);
            form->addRow(name, value);
        };
        add(tr("Node status"), m_status);
        add(tr("Network"), m_chain);
        add(tr("Block height"), m_blocks);
        add(tr("Header height"), m_headers);
        add(tr("Verification progress"), m_sync);
        add(tr("Peer connections"), m_peers);
        add(tr("Network activity"), m_network);
        add(tr("Mempool"), m_mempool);
        add(tr("Received"), m_received);
        add(tr("Sent"), m_sent);
        layout->addLayout(form);

        auto* close_button = new QPushButton(tr("Close"), this);
        close_button->setDefault(true);
        connect(close_button, &QPushButton::clicked, this, &QDialog::accept);
        layout->addWidget(close_button, 0, Qt::AlignRight);

        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, [this] { refresh(); });
        if (model) {
            connect(model, &QObject::destroyed, this, [this] {
                m_model = nullptr;
                m_timer->stop();
                refresh();
            });
        }
        refresh();
        m_timer->start(3000);
    }

private:
    void refresh()
    {
        if (!m_model) {
            const QString unavailable = tr("Unavailable");
            m_status->setText(unavailable);
            m_chain->setText(unavailable);
            m_blocks->setText(unavailable);
            m_headers->setText(unavailable);
            m_sync->setText(unavailable);
            m_peers->setText(unavailable);
            m_network->setText(unavailable);
            m_mempool->setText(unavailable);
            m_received->setText(unavailable);
            m_sent->setText(unavailable);
            return;
        }

        // Read cached/lock-protected node statistics only. Never run RPC calls
        // from the GUI thread while refreshing this dialog.
        auto& node = m_model->node();
        m_status->setText(node.isLoadingBlocks() ? tr("Loading blocks")
            : node.isInitialBlockDownload() ? tr("Synchronizing") : tr("Running"));
        m_chain->setText(QString::fromStdString(Params().GetChainTypeString()));
        m_blocks->setText(QString::number(node.getNumBlocks()));
        const int header_height = m_model->getHeaderTipHeight();
        m_headers->setText(header_height >= 0 ? QString::number(header_height) : tr("Unavailable"));

        const double progress = std::clamp(node.getVerificationProgress(), 0.0, 1.0);
        m_sync->setText(QStringLiteral("%1%").arg(progress * 100.0, 0, 'f', 2));

        m_peers->setText(tr("%1 total (%2 inbound, %3 outbound)")
            .arg(m_model->getNumConnections())
            .arg(m_model->getNumConnections(CONNECTIONS_IN))
            .arg(m_model->getNumConnections(CONNECTIONS_OUT)));
        m_network->setText(node.getNetworkActive() ? tr("Active") : tr("Inactive"));
        m_mempool->setText(tr("%1 transactions").arg(static_cast<qulonglong>(node.getMempoolSize())));

        const int64_t received = std::max<int64_t>(0, node.getTotalBytesRecv());
        const int64_t sent = std::max<int64_t>(0, node.getTotalBytesSent());
        m_received->setText(formatNodeBytes(static_cast<uint64_t>(received)));
        m_sent->setText(formatNodeBytes(static_cast<uint64_t>(sent)));
    }

    ClientModel* m_model;
    QTimer* m_timer{nullptr};
    QLabel *m_status{nullptr}, *m_chain{nullptr}, *m_blocks{nullptr}, *m_headers{nullptr};
    QLabel *m_sync{nullptr}, *m_peers{nullptr}, *m_network{nullptr}, *m_mempool{nullptr};
    QLabel *m_received{nullptr}, *m_sent{nullptr};
};

Q_DECLARE_METATYPE(interfaces::WalletBalances)

class TxViewDelegate : public QAbstractItemDelegate
{
    Q_OBJECT
public:
    explicit TxViewDelegate(const PlatformStyle* _platformStyle, QObject* parent = nullptr)
        : QAbstractItemDelegate(parent), platformStyle(_platformStyle)
    {
        connect(this, &TxViewDelegate::width_changed, this, &TxViewDelegate::sizeHintChanged);
    }

    inline void paint(QPainter *painter, const QStyleOptionViewItem &option,
                      const QModelIndex &index ) const override
    {
        painter->save();

        QIcon icon = qvariant_cast<QIcon>(index.data(TransactionTableModel::RawDecorationRole));
        QRect mainRect = option.rect;
        QRect decorationRect(mainRect.topLeft(), QSize(DECORATION_SIZE, DECORATION_SIZE));
        int xspace = DECORATION_SIZE + 8;
        int ypad = 6;
        int halfheight = (mainRect.height() - 2*ypad)/2;
        QRect amountRect(mainRect.left() + xspace, mainRect.top()+ypad, mainRect.width() - xspace, halfheight);
        QRect addressRect(mainRect.left() + xspace, mainRect.top()+ypad+halfheight, mainRect.width() - xspace, halfheight);
        icon = platformStyle->SingleColorIcon(icon);
        icon.paint(painter, decorationRect);

        QDateTime date = index.data(TransactionTableModel::DateRole).toDateTime();
        QString address = index.data(Qt::DisplayRole).toString();
        qint64 amount = index.data(TransactionTableModel::AmountRole).toLongLong();
        bool confirmed = index.data(TransactionTableModel::ConfirmedRole).toBool();
        QVariant value = index.data(Qt::ForegroundRole);
        QColor foreground = option.palette.color(QPalette::Text);
        if(value.canConvert<QBrush>())
        {
            QBrush brush = qvariant_cast<QBrush>(value);
            foreground = brush.color();
        }

        painter->setPen(foreground);
        QRect boundingRect;
        painter->drawText(addressRect, Qt::AlignLeft | Qt::AlignVCenter, address, &boundingRect);

        if(amount < 0)
        {
            foreground = COLOR_NEGATIVE;
        }
        else if(!confirmed)
        {
            foreground = COLOR_UNCONFIRMED;
        }
        else
        {
            foreground = option.palette.color(QPalette::Text);
        }
        painter->setPen(foreground);
        QString amountText = BitcoinUnits::formatWithUnit(unit, amount, true, BitcoinUnits::SeparatorStyle::ALWAYS);
        if(!confirmed)
        {
            amountText = QString("[") + amountText + QString("]");
        }

        QRect amount_bounding_rect;
        painter->drawText(amountRect, Qt::AlignRight | Qt::AlignVCenter, amountText, &amount_bounding_rect);

        painter->setPen(option.palette.color(QPalette::Text));
        QRect date_bounding_rect;
        painter->drawText(amountRect, Qt::AlignLeft | Qt::AlignVCenter, GUIUtil::dateTimeStr(date), &date_bounding_rect);

        // 0.4*date_bounding_rect.width() is used to visually distinguish a date from an amount.
        const int minimum_width = 1.4 * date_bounding_rect.width() + amount_bounding_rect.width();
        const auto search = m_minimum_width.find(index.row());
        if (search == m_minimum_width.end() || search->second != minimum_width) {
            m_minimum_width[index.row()] = minimum_width;
            Q_EMIT width_changed(index);
        }

        painter->restore();
    }

    inline QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto search = m_minimum_width.find(index.row());
        const int minimum_text_width = search == m_minimum_width.end() ? 0 : search->second;
        return {DECORATION_SIZE + 8 + minimum_text_width, DECORATION_SIZE};
    }

    BitcoinUnit unit{BitcoinUnit::BTC};

Q_SIGNALS:
    //! An intermediate signal for emitting from the `paint() const` member function.
    void width_changed(const QModelIndex& index) const;

private:
    const PlatformStyle* platformStyle;
    mutable std::map<int, int> m_minimum_width;
};

#include <qt/overviewpage.moc>

OverviewPage::OverviewPage(const PlatformStyle *platformStyle, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::OverviewPage),
    m_platform_style{platformStyle},
    txdelegate(new TxViewDelegate(platformStyle, this))
{
    ui->setupUi(this);

    // Give the Overview page a clearer visual hierarchy while retaining the
    // active Qt palette so the wallet follows the user's light/dark theme.
    ui->topLayout->setContentsMargins(16, 16, 16, 16);
    ui->topLayout->setSpacing(12);
    ui->horizontalLayout->setSpacing(12);

    // Keep the most common wallet actions immediately accessible from Home.
    // The card uses the active palette so it remains readable in light and dark
    // themes without introducing a separate styling system.
    auto* quick_actions = new QFrame(this);
    quick_actions->setObjectName(QStringLiteral("quickActionsCard"));
    quick_actions->setFrameShape(QFrame::StyledPanel);
    quick_actions->setStyleSheet(QStringLiteral(
        "QFrame#quickActionsCard { background-color: palette(base);"
        " border: 1px solid palette(mid); border-radius: 8px; }"
        "QFrame#quickActionsCard QLabel { border: none; background: transparent; }"));

    auto* quick_layout = new QVBoxLayout(quick_actions);
    quick_layout->setContentsMargins(14, 10, 14, 10);
    quick_layout->setSpacing(8);

    auto* actions_row = new QHBoxLayout();
    auto* actions_title = new QLabel(tr("Quick actions"), quick_actions);
    QFont actions_font = actions_title->font();
    actions_font.setBold(true);
    actions_title->setFont(actions_font);
    actions_row->addWidget(actions_title);
    actions_row->addStretch();

    auto* send_button = new QPushButton(tr("Send ELITE"), quick_actions);
    send_button->setToolTip(tr("Create a payment to another ELITE address."));
    send_button->setMinimumHeight(34);
    auto* receive_button = new QPushButton(tr("Receive ELITE"), quick_actions);
    receive_button->setToolTip(tr("Create a payment request and share your address."));
    receive_button->setMinimumHeight(34);
    auto* mining_button = new QPushButton(tr("Mine ELITE"), quick_actions);
    mining_button->setToolTip(tr("Open the built-in ELITE mining dashboard."));
    mining_button->setMinimumHeight(34);
    auto* node_button = new QPushButton(tr("Node status"), quick_actions);
    node_button->setToolTip(tr("Inspect synchronization, peer connections, mempool, and network traffic."));
    node_button->setMinimumHeight(34);
    actions_row->addWidget(send_button);
    actions_row->addWidget(receive_button);
    actions_row->addWidget(mining_button);
    actions_row->addWidget(node_button);
    quick_layout->addLayout(actions_row);

    m_network_status = new QLabel(tr("Network: waiting for node…"), quick_actions);
    m_network_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    quick_layout->addWidget(m_network_status);

    connect(send_button, &QPushButton::clicked, this, &OverviewPage::sendCoinsClicked);
    connect(receive_button, &QPushButton::clicked, this, &OverviewPage::receiveCoinsClicked);
    connect(mining_button, &QPushButton::clicked, this, &OverviewPage::miningClicked);
    connect(node_button, &QPushButton::clicked, this, &OverviewPage::showNodeCenter);
    ui->topLayout->insertWidget(1, quick_actions);

    // Keep wallet security information visible without implying that a backup
    // recorded by this installation is still present or restorable.
    auto* safety_card = new QFrame(this);
    safety_card->setObjectName(QStringLiteral("walletSafetyCard"));
    safety_card->setFrameShape(QFrame::StyledPanel);
    safety_card->setStyleSheet(QStringLiteral(
        "QFrame#walletSafetyCard { background-color: palette(base);"
        " border: 1px solid palette(mid); border-radius: 8px; }"
        "QFrame#walletSafetyCard QLabel { border: none; background: transparent; }"));

    auto* safety_layout = new QVBoxLayout(safety_card);
    safety_layout->setContentsMargins(14, 10, 14, 10);
    safety_layout->setSpacing(8);

    auto* safety_header = new QHBoxLayout();
    auto* safety_title = new QLabel(tr("Wallet safety"), safety_card);
    QFont safety_font = safety_title->font();
    safety_font.setBold(true);
    safety_title->setFont(safety_font);
    safety_header->addWidget(safety_title);
    safety_header->addStretch();

    auto* backup_button = new QPushButton(tr("Back up wallet"), safety_card);
    backup_button->setMinimumHeight(32);
    safety_header->addWidget(backup_button);
    safety_layout->addLayout(safety_header);

    m_wallet_safety_status = new QLabel(tr("Checking wallet safety…"), safety_card);
    m_wallet_safety_status->setWordWrap(true);
    m_wallet_safety_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    safety_layout->addWidget(m_wallet_safety_status);

    connect(backup_button, &QPushButton::clicked, this, &OverviewPage::backupWalletClicked);
    ui->topLayout->insertWidget(2, safety_card);

    const QString card_style = QStringLiteral(
        "QFrame {"
        " background-color: palette(base);"
        " border: 1px solid palette(mid);"
        " border-radius: 8px;"
        "}"
        "QFrame QLabel { border: none; background: transparent; }"
        "QFrame QPushButton { border: none; background: transparent; }");
    ui->frame->setFrameShape(QFrame::NoFrame);
    ui->frame->setFrameShadow(QFrame::Plain);
    ui->frame->setStyleSheet(card_style);
    ui->frame_2->setFrameShape(QFrame::NoFrame);
    ui->frame_2->setFrameShadow(QFrame::Plain);
    ui->frame_2->setStyleSheet(card_style);

    QFont section_font = ui->label_5->font();
    section_font.setBold(true);
    section_font.setPointSize(section_font.pointSize() + 1);
    ui->label_5->setFont(section_font);
    ui->label_4->setFont(section_font);

    QFont balance_font = ui->labelBalance->font();
    balance_font.setBold(true);
    balance_font.setPointSize(balance_font.pointSize() + 6);
    ui->labelBalance->setFont(balance_font);

    QFont total_font = ui->labelTotal->font();
    total_font.setBold(true);
    ui->labelTotal->setFont(total_font);

    ui->verticalLayout_4->setContentsMargins(16, 14, 16, 16);
    ui->verticalLayout->setContentsMargins(16, 14, 16, 16);

    // use a SingleColorIcon for the "out of sync warning" icon
    QIcon icon = m_platform_style->SingleColorIcon(QStringLiteral(":/icons/warning"));
    ui->labelTransactionsStatus->setIcon(icon);
    ui->labelWalletStatus->setIcon(icon);

    // Recent transactions
    ui->listTransactions->setItemDelegate(txdelegate);
    ui->listTransactions->setIconSize(QSize(DECORATION_SIZE, DECORATION_SIZE));
    ui->listTransactions->setMinimumHeight(NUM_ITEMS * (DECORATION_SIZE + 2));
    ui->listTransactions->setAttribute(Qt::WA_MacShowFocusRect, false);

    connect(ui->listTransactions, &TransactionOverviewWidget::clicked, this, &OverviewPage::handleTransactionClicked);

    // start with displaying the "out of sync" warnings
    showOutOfSyncWarning(true);
    connect(ui->labelWalletStatus, &QPushButton::clicked, this, &OverviewPage::outOfSyncWarningClicked);
    connect(ui->labelTransactionsStatus, &QPushButton::clicked, this, &OverviewPage::outOfSyncWarningClicked);
}

void OverviewPage::handleTransactionClicked(const QModelIndex &index)
{
    if(filter)
        Q_EMIT transactionClicked(filter->mapToSource(index));
}

void OverviewPage::setPrivacy(bool privacy)
{
    m_privacy = privacy;
    clientModel->getOptionsModel()->setOption(OptionsModel::OptionID::MaskValues, privacy);
    const auto& balances = walletModel->getCachedBalance();
    if (balances.balance != -1) {
        setBalance(balances);
    }

    ui->listTransactions->setVisible(!m_privacy);

    const QString status_tip = m_privacy ? tr("Privacy mode activated for the Overview tab. To unmask the values, uncheck Settings->Mask values.") : "";
    setStatusTip(status_tip);
    QStatusTipEvent event(status_tip);
    QApplication::sendEvent(this, &event);
}

OverviewPage::~OverviewPage()
{
    delete ui;
}

void OverviewPage::setBalance(const interfaces::WalletBalances& balances)
{
    BitcoinUnit unit = walletModel->getOptionsModel()->getDisplayUnit();
    ui->labelBalance->setText(BitcoinUnits::formatWithPrivacy(unit, balances.balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
    ui->labelUnconfirmed->setText(BitcoinUnits::formatWithPrivacy(unit, balances.unconfirmed_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
    ui->labelImmature->setText(BitcoinUnits::formatWithPrivacy(unit, balances.immature_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
    ui->labelTotal->setText(BitcoinUnits::formatWithPrivacy(unit, balances.balance + balances.unconfirmed_balance + balances.immature_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
    // only show immature (newly mined) balance if it's non-zero, so as not to complicate things
    // for the non-mining users
    bool showImmature = balances.immature_balance != 0;

    ui->labelImmature->setVisible(showImmature);
    ui->labelImmatureText->setVisible(showImmature);
}

void OverviewPage::setClientModel(ClientModel *model)
{
    this->clientModel = model;
    if (model) {
        // Show warning, for example if this is a prerelease version
        connect(model, &ClientModel::alertsChanged, this, &OverviewPage::updateAlerts);
        updateAlerts(model->getStatusBarWarnings());

        m_network_peers = model->getNumConnections();
        m_sync_percentage = -1;
        updateNetworkStatus();
        connect(model, &ClientModel::numConnectionsChanged, this, [this](int count) {
            m_network_peers = count;
            updateNetworkStatus();
        });
        connect(model, &ClientModel::numBlocksChanged, this,
            [this](int, const QDateTime&, double progress, SyncType, SynchronizationState) {
                m_sync_percentage = progress < 0.999
                    ? qBound(0, qRound(progress * 100.0), 100)
                    : 100;
                updateNetworkStatus();
            });

        connect(model->getOptionsModel(), &OptionsModel::fontForMoneyChanged, this, &OverviewPage::setMonospacedFont);
        setMonospacedFont(clientModel->getOptionsModel()->getFontForMoney());
    } else if (m_network_status) {
        m_network_peers = 0;
        m_sync_percentage = -1;
        updateNetworkStatus();
    }
}

void OverviewPage::showNodeCenter()
{
    NodeCenterDialog dialog(clientModel, this);
    dialog.exec();
}

void OverviewPage::updateNetworkStatus()
{
    if (!m_network_status) return;
    if (!clientModel) {
        m_network_status->setText(tr("Network: unavailable"));
    } else if (m_sync_percentage < 0) {
        m_network_status->setText(tr("Network: %1 peer connection(s)").arg(m_network_peers));
    } else if (m_sync_percentage < 100) {
        m_network_status->setText(
            tr("Network: %1 peer connection(s) · Synchronizing (%2%)").arg(m_network_peers).arg(m_sync_percentage));
    } else {
        m_network_status->setText(tr("Network: %1 peer connection(s) · Synchronized").arg(m_network_peers));
    }
}

void OverviewPage::updateWalletSafetyStatus()
{
    if (!m_wallet_safety_status) return;
    if (!walletModel) {
        m_wallet_safety_status->setText(tr("Wallet safety information is unavailable."));
        return;
    }

    QStringList status;
    switch (walletModel->getEncryptionStatus()) {
    case WalletModel::NoKeys:
        status.append(tr("Keys: This wallet does not store private keys."));
        break;
    case WalletModel::Unencrypted:
        status.append(tr("Encryption: Not enabled. Anyone with access to this wallet file may be able to spend its funds."));
        break;
    case WalletModel::Locked:
        status.append(tr("Encryption: Enabled; the wallet is currently locked."));
        break;
    case WalletModel::Unlocked:
        status.append(tr("Encryption: Enabled; the wallet is currently unlocked."));
        break;
    }

    QSettings settings;
    const QDateTime last_backup = settings.value(walletBackupSettingsKey(walletModel->getWalletName())).toDateTime();
    if (!last_backup.isValid()) {
        status.append(tr("Backup history: No successful backup has been recorded by this installation. This does not mean that no backup exists."));
    } else {
        status.append(tr("Last backup recorded by this installation: %1. The backup file is not checked automatically.")
            .arg(QLocale().toString(last_backup.toLocalTime(), QLocale::ShortFormat)));
    }
    m_wallet_safety_status->setText(status.join(QLatin1Char('\n')));
}

void OverviewPage::recordWalletBackup()
{
    if (!walletModel) return;

    QSettings settings;
    settings.setValue(walletBackupSettingsKey(walletModel->getWalletName()), QDateTime::currentDateTimeUtc());
    settings.sync();
    if (settings.status() == QSettings::NoError) {
        updateWalletSafetyStatus();
    }
}

void OverviewPage::setWalletModel(WalletModel *model)
{
    this->walletModel = model;
    if(model && model->getOptionsModel())
    {
        // Set up transaction list
        filter.reset(new TransactionFilterProxy());
        filter->setSourceModel(model->getTransactionTableModel());
        filter->setDynamicSortFilter(true);
        filter->setSortRole(Qt::EditRole);
        filter->setShowInactive(false);
        filter->sort(TransactionTableModel::Date, Qt::DescendingOrder);

        ui->listTransactions->setModel(filter.get());
        ui->listTransactions->setModelColumn(TransactionTableModel::ToAddress);

        connect(filter.get(), &TransactionFilterProxy::rowsInserted, this, &OverviewPage::LimitTransactionRows);
        connect(filter.get(), &TransactionFilterProxy::rowsRemoved, this, &OverviewPage::LimitTransactionRows);
        connect(filter.get(), &TransactionFilterProxy::rowsMoved, this, &OverviewPage::LimitTransactionRows);
        LimitTransactionRows();
        // Keep up to date with wallet
        setBalance(model->getCachedBalance());
        connect(model, &WalletModel::balanceChanged, this, &OverviewPage::setBalance);
        connect(model, &WalletModel::encryptionStatusChanged, this, &OverviewPage::updateWalletSafetyStatus);
        updateWalletSafetyStatus();

        connect(model->getOptionsModel(), &OptionsModel::displayUnitChanged, this, &OverviewPage::updateDisplayUnit);
    }

    // update the display unit, to not use the default ("BTC")
    updateDisplayUnit();
}

void OverviewPage::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::PaletteChange) {
        QIcon icon = m_platform_style->SingleColorIcon(QStringLiteral(":/icons/warning"));
        ui->labelTransactionsStatus->setIcon(icon);
        ui->labelWalletStatus->setIcon(icon);
    }

    QWidget::changeEvent(e);
}

// Only show most recent NUM_ITEMS rows
void OverviewPage::LimitTransactionRows()
{
    if (filter && ui->listTransactions && ui->listTransactions->model() && filter.get() == ui->listTransactions->model()) {
        for (int i = 0; i < filter->rowCount(); ++i) {
            ui->listTransactions->setRowHidden(i, i >= NUM_ITEMS);
        }
    }
}

void OverviewPage::updateDisplayUnit()
{
    if (walletModel && walletModel->getOptionsModel()) {
        const auto& balances = walletModel->getCachedBalance();
        if (balances.balance != -1) {
            setBalance(balances);
        }

        // Update txdelegate->unit with the current unit
        txdelegate->unit = walletModel->getOptionsModel()->getDisplayUnit();

        ui->listTransactions->update();
    }
}

void OverviewPage::updateAlerts(const QString &warnings)
{
    this->ui->labelAlerts->setVisible(!warnings.isEmpty());
    this->ui->labelAlerts->setText(warnings);
}

void OverviewPage::showOutOfSyncWarning(bool fShow)
{
    ui->labelWalletStatus->setVisible(fShow);
    ui->labelTransactionsStatus->setVisible(fShow);
}

void OverviewPage::setMonospacedFont(const QFont& f)
{
    ui->labelBalance->setFont(f);
    ui->labelUnconfirmed->setFont(f);
    ui->labelImmature->setFont(f);
    ui->labelTotal->setFont(f);
}
