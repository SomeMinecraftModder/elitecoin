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

#include <QAbstractItemDelegate>
#include <QApplication>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <QStatusTipEvent>

#include <algorithm>
#include <map>

#define DECORATION_SIZE 54
#define NUM_ITEMS 5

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
    actions_row->addWidget(send_button);
    actions_row->addWidget(receive_button);
    actions_row->addWidget(mining_button);
    quick_layout->addLayout(actions_row);

    m_network_status = new QLabel(tr("Network: waiting for node…"), quick_actions);
    m_network_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    quick_layout->addWidget(m_network_status);

    connect(send_button, &QPushButton::clicked, this, &OverviewPage::sendCoinsClicked);
    connect(receive_button, &QPushButton::clicked, this, &OverviewPage::receiveCoinsClicked);
    connect(mining_button, &QPushButton::clicked, this, &OverviewPage::miningClicked);
    ui->topLayout->insertWidget(1, quick_actions);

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
