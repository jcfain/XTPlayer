#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "lib/common/fullscreenmodaldialog.h"
#include <QProcess>
#include <QStandardPaths>

MainWindow::MainWindow(XTEngine* xtengine, QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    m_xtengine = xtengine;
    xtengine->setParent(this);
    connect(m_xtengine, &XTEngine::stopAllMedia, this, &MainWindow::stopMedia);

    // Debounce fullscreen toggles: a double-click that exits fullscreen can
    // have its remaining events re-delivered to the re-parented (windowed)
    // view, which would immediately re-enter fullscreen. Ignore toggles that
    // arrive within a short window of the previous one.
    m_fullscreenToggleDebounce.setSingleShot(true);
    m_fullscreenToggleDebounce.setInterval(600);

    connect(this, &XTEngine::destroyed, this, []() {
        LogHandler::Debug("XTPlayer destroyed");
    });

    QPixmap pixmap("://images/XTP_Splash.png");
    loadingSplash = new QSplashScreen(pixmap);
    loadingSplash->setStyleSheet("color: white");
    loadingSplash->show();
    loadingSplash->raise();

    QString fullVersion("XTP: v"+ XTPSettings::XTPVersionTimeStamp + "\nXTE: v" + SettingsHandler::XTEVersionTimeStamp);

    ui->setupUi(this);
    loadingSplash->showMessage(fullVersion + tr("\nLoading Settings..."), Qt::AlignBottom, Qt::white);

    _xSettings = new SettingsDialog(this);
    if(!SettingsHandler::GetHashedPass().isEmpty()) {
        int tries = 1;
        while(_isPasswordIncorrect != PasswordResponse::CANCEL && _isPasswordIncorrect == PasswordResponse::INCORRECT)
        {
            _isPasswordIncorrect = DialogHandler::checkPass(this, SettingsHandler::GetHashedPass());
            if(_isPasswordIncorrect == PasswordResponse::CANCEL)
            {
                QTimer::singleShot(0, this, SLOT(onPasswordIncorrect()));
                return;
            }
            else if(_isPasswordIncorrect == PasswordResponse::INCORRECT)
            {
                switch(tries) {
                    case 1:
                        DialogHandler::MessageBox(this, tr("Wrong!"), XLogLevel::Critical);
                    break;
                    case 2:
                        DialogHandler::MessageBox(this, tr("Nope!"), XLogLevel::Critical);
                    break;
                    case 3:
                        DialogHandler::MessageBox(this, tr("K thx byyye!"), XLogLevel::Critical);
                    break;
                }

                if( tries >= 3)
                {
                    QTimer::singleShot(0, this, SLOT(onPasswordIncorrect()));
                    return;
                }
            }
            tries++;
        }
    }

//    if(arguments.length() > 0)
//    {
//        foreach(QString arg, arguments)
//        {
//            if(arg.toLower().startsWith("--verbose")) {
//                LogHandler::Debug("Starting in verbose mode");
//                LogHandler::setUserDebug(true);
//                LogHandler::setQtDebuging(true);
//            } else if(arg.toLower().startsWith("--debug")) {
//                LogHandler::Debug("Starting in debug mode");
//                LogHandler::setUserDebug(true);
//            } else if(arg.toLower().startsWith("--reset")) {
//                LogHandler::Debug("Resettings settings to default!");
//                SettingsHandler::Default();
//            } else
//            if(arg.toLower().startsWith("--resetwindow")) {
//                LogHandler::Debug("Resettings window size to default!");
//                XTPSettings::resetWindowSize();
//            }
//        }
//    }

    _dlnaScriptLinksDialog = new DLNAScriptLinks(this);

    loadingSplash->showMessage(fullVersion + tr("\nLoading UI..."), Qt::AlignBottom, Qt::white);

    textToSpeech = new QTextToSpeech(this);
    _xSettings->initializeVoice(textToSpeech);

    backgroundProcessingStatusProgress = new QProgressBar(this);
    backgroundProcessingStatusProgress->setMaximum(100);
    backgroundProcessingStatusProgress->setMinimum(0);
    backgroundProcessingStatusProgress->setMaximumWidth(250);
    backgroundProcessingStatusProgress->setMinimumWidth(250);
    backgroundProcessingStatusProgress->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    ui->statusbar->addWidget(backgroundProcessingStatusProgress);
    backgroundProcessingStatusLabel = new QLabel(this);
    ui->statusbar->addWidget(backgroundProcessingStatusLabel);

    deoConnectionStatusLabel = new QLabel(this);
    deoRetryConnectionButton = new QPushButton(this);
    deoRetryConnectionButton->hide();
    deoRetryConnectionButton->setProperty("cssClass", "retryButton");
    deoRetryConnectionButton->setText(tr("HereSphere Retry"));
    ui->statusbar->addPermanentWidget(deoConnectionStatusLabel);
    ui->statusbar->addPermanentWidget(deoRetryConnectionButton);

    vrConnectionStatusLabel = new QLabel(this);
    vrRetryConnectionButton = new QPushButton(this);
    vrRetryConnectionButton->hide();
    vrRetryConnectionButton->setProperty("cssClass", "retryButton");
    vrRetryConnectionButton->setText(tr("Whirligig Retry"));
    ui->statusbar->addPermanentWidget(vrConnectionStatusLabel);
    ui->statusbar->addPermanentWidget(vrRetryConnectionButton);

    xtpWebStatusLabel = new QLabel(this);
    ui->statusbar->addPermanentWidget(xtpWebStatusLabel);

    connectionStatusLabel = new QLabel(this);
    connectionStatusLabel->setObjectName("connectionStatusLabel");
    retryConnectionButton = new QPushButton(this);
    retryConnectionButton->hide();
    retryConnectionButton->setProperty("cssClass", "retryButton");
    retryConnectionButton->setText(tr("TCode Retry"));
    ui->statusbar->addPermanentWidget(connectionStatusLabel);
    ui->statusbar->addPermanentWidget(retryConnectionButton);

    gamepadConnectionStatusLabel = new QLabel(this);
    ui->statusbar->addPermanentWidget(gamepadConnectionStatusLabel);

    settingsButton = new QPushButton(this);
    settingsButton->setObjectName(QString::fromUtf8("settingsButton"));
    settingsButton->setProperty("cssClass", "settingsButton");
    settingsButton->setMinimumSize(QSize(0, 20));
    QIcon icon5;
    icon5.addFile(QString::fromUtf8("://images/icons/settings-black.png"), QSize(), QIcon::Normal, QIcon::Off);
    settingsButton->setIcon(icon5);
    settingsButton->setIconSize(QSize(20, 20));
    settingsButton->setFlat(true);
    connect(settingsButton, &QPushButton::clicked, this, &MainWindow::on_actionSettings_triggered);
    ui->statusbar->addPermanentWidget(settingsButton);

    _mediaFrame = new QFrame(this);
    _mediaGrid = new QGridLayout(_mediaFrame);
    _mediaFrame->setLayout(_mediaGrid);
    _mediaFrame->setContentsMargins(0,0,0,0);

    _controlsHomePlaceHolderFrame = new QFrame(this);
    _controlsHomePlaceHolderGrid = new QGridLayout(_controlsHomePlaceHolderFrame);
    _controlsHomePlaceHolderFrame->setLayout(_controlsHomePlaceHolderGrid);

    _playerControlsFrame = new PlayerControls(this);
    _controlsHomePlaceHolderGrid->addWidget(_playerControlsFrame, 0, 0);

    ui->mediaAndControlsGrid->addWidget(_mediaFrame, 0, 0, 19, 3);
    ui->mediaAndControlsGrid->addWidget(_controlsHomePlaceHolderFrame, 20, 0, 1, 3);

    _playerControlsFrame->setVolume(SettingsHandler::getPlayerVolume());

    libraryList = new XLibraryList(this);

    _playListViewModel = new PlaylistViewModel(m_xtengine->mediaLibraryHandler(), this);

    _librarySortFilterProxyModel = new LibrarySortFilterProxyModel(m_xtengine->mediaLibraryHandler(), this);
    auto libraryListViewModel = new LibraryListViewModel(m_xtengine->mediaLibraryHandler(), this);
    _librarySortFilterProxyModel->setSourceModel(libraryListViewModel);
    libraryList->setModel(_librarySortFilterProxyModel);

    QScroller::grabGesture(libraryList->viewport(), QScroller::LeftMouseButtonGesture);
    auto scroller = QScroller::scroller(libraryList->viewport());
    QScrollerProperties scrollerProperties;
    QVariant overshootPolicy = QVariant::fromValue<QScrollerProperties::OvershootPolicy>(QScrollerProperties::OvershootAlwaysOff);
    scrollerProperties.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy, overshootPolicy);
    QScroller::scroller(libraryList)->setScrollerProperties(scrollerProperties);
    scroller->setScrollerProperties(scrollerProperties);
    //ui->libraryGrid->addWidget(libraryList, 1, 0, 20, 12);

    ui->libraryGrid->setSpacing(5);
    ui->libraryGrid->setColumnMinimumWidth(0, 0);

    _videoPreviewWidget = new XVideoPreviewWidget(this);
    _videoPreviewWidget->hide();

    videoHandler = new VideoHandler(_playerControlsFrame, libraryList, _videoPreviewWidget, this);
    _mediaGrid->addWidget(videoHandler, 0, 0, 3, 5);
    // _mediaGrid->setMargin(0);
    _mediaGrid->setContentsMargins(0,0,0,0);

    backLibraryButton = new QPushButton(this);
    backLibraryButton->setProperty("id", "backLibraryButton");
    QIcon backIcon("://images/icons/back.svg");
    backLibraryButton->setIcon(backIcon);
    // ui->libraryGrid->addWidget(backLibraryButton, 0, 0);
    backLibraryButton->hide();

    windowedLibraryButton = new QPushButton(this);
    windowedLibraryButton->setProperty("id", "windowedLibraryButton");
    QIcon windowedIcon("://images/icons/windowed.svg");
    windowedLibraryButton->setIcon(windowedIcon);
    // ui->libraryGrid->addWidget(windowedLibraryButton, 0, ui->libraryGrid->columnCount() - 1);

    libraryWindow = new LibraryWindow(this);
    libraryWindow->setProperty("id", "libraryWindow");
    libraryWindow->hide();

    randomizeLibraryButton = new QPushButton(this);
    randomizeLibraryButton->setProperty("id", "randomizeLibraryButton");
    QIcon reloadIcon("://images/icons/reload.svg");
    randomizeLibraryButton->setIcon(reloadIcon);
    // ui->libraryGrid->addWidget(randomizeLibraryButton, 0, ui->libraryGrid->columnCount() - 2);
    randomizeLibraryButton->hide();

    editPlaylistButton = new QPushButton(this);
    editPlaylistButton->setProperty("id", "editPlaylistButton");
    QIcon editIcon("://images/icons/edit.svg");
    editPlaylistButton->setIcon(editIcon);
    // ui->libraryGrid->addWidget(editPlaylistButton, 0, ui->libraryGrid->columnCount() - 2);
    editPlaylistButton->hide();

    savePlaylistButton = new QPushButton(this);
    savePlaylistButton->setProperty("id", "savePlaylistButton");
    QIcon saveIcon("://images/icons/save.svg");
    savePlaylistButton->setIcon(saveIcon);
    // ui->libraryGrid->addWidget(savePlaylistButton, 0, ui->libraryGrid->columnCount() - 3);
    savePlaylistButton->hide();

    cancelEditPlaylistButton = new QPushButton(this);
    cancelEditPlaylistButton->setProperty("id", "cancelEditPlaylistButton");
    QIcon xIcon("://images/icons/x.svg");
    cancelEditPlaylistButton->setIcon(xIcon);
    // ui->libraryGrid->addWidget(cancelEditPlaylistButton, 0, ui->libraryGrid->columnCount() - 2);
    cancelEditPlaylistButton->hide();

    libraryFilterLineEdit = new QLineEdit(this);
    libraryFilterLineEdit->setPlaceholderText(tr("Filter"));
    libraryFilterLineEdit->setToolTip(tr("Filter media by text"));
    // ui->libraryGrid->addWidget(libraryFilterLineEdit, 0, 1, 1, ui->libraryGrid->columnCount() - 5);
    connect(libraryFilterLineEdit, &QLineEdit::textChanged, this, [this](QString value) {
        _librarySortFilterProxyModel->onFilterChanged(value);
        libraryFilterLineEditClear->setEnabled(!value.isEmpty() || !libraryFilterTagsPopup->isHidden());

    });
    libraryFilterTagsButton = new QPushButton(this);
    libraryFilterTagsButton->setProperty("id", "tagFilterButton");
    QIcon tagIcon("://images/icons/tag.svg");
    libraryFilterTagsButton->setIcon(tagIcon);
    libraryFilterTagsButton->setToolTip(tr("Select tags to filter"));
    libraryFilterTagsButton->setCheckable(true);
    // ui->libraryGrid->addWidget(libraryFilterTagsButton, 0, 7);

    libraryFilterTagsPopup = new QWidget(libraryFilterTagsButton);
    libraryFilterTagsPopup->setWindowFlag(Qt::Popup, true);
    libraryFilterTagsPopup->setLayout(new QGridLayout(libraryFilterTagsButton));
    libraryFilterTagsPopup->hide();

    setupTagsPopup();
    connect(libraryFilterTagsButton, &QPushButton::toggled, this, [this](bool checked) {
        if(checked) {
            auto parentWidget = libraryFilterTagsPopup->parentWidget();
            int parentGlobalX = parentWidget->mapToGlobal( parentWidget->rect().center() ).x();
            //push it to the left by half of its width
            int x = parentGlobalX - libraryFilterTagsPopup->width() / 2;

            int y = parentWidget->mapToGlobal( QPoint(0, parentWidget->geometry().height() ) ).y();

            libraryFilterTagsPopup->show();
            libraryFilterTagsPopup->move(x,y);
        } else {
            libraryFilterTagsPopup->hide();
        }
    });

    libraryFilterLineEditClear = new QPushButton(this);
    libraryFilterLineEditClear->setProperty("id", "tagFilterButton");
    QIcon clearFilterIcon("://images/icons/x.svg");
    libraryFilterLineEditClear->setToolTip(tr("Clear the current filter criteria"));
    libraryFilterLineEditClear->setIcon(clearFilterIcon);
    libraryFilterLineEditClear->setEnabled(false);
    // // ui->libraryGrid->addWidget(libraryFilterLineEditClear, 0, 7);
    connect(libraryFilterLineEditClear, &QPushButton::clicked, this, [this](){
        libraryFilterLineEdit->clear();

        auto chackboxes = libraryFilterTagsPopup->findChildren<QCheckBox *>();
        for(int i = 0; i < chackboxes.count(); ++i)
            {
            auto checkbox = chackboxes[i];
            if(checkbox->isChecked())
                checkbox->click();
        }
        libraryFilterLineEditClear->setEnabled(false);
    });


    ui->libraryFrame->setFrameShadow(QFrame::Sunken);

    libraryLoadingLabel = new QLabel(ui->libraryFrame);
    libraryLoadingLabel->setAttribute(Qt::WA_NoMousePropagation);
    libraryLoadingMovie = new QMovie("://images/Eclipse-1s-loading-200px.gif", nullptr, libraryLoadingLabel);
    libraryLoadingMovie->setScaledSize({200,200});
    libraryLoadingLabel->setMovie(libraryLoadingMovie);
    libraryLoadingInfoLabel = new QLabel(this);
    //libraryLoadingLabel->setStyleSheet("* {background-color: rgba(128,128,128, 0.5)}");
    libraryLoadingLabel->setProperty("cssClass", "libraryLoadingSpinner");
    libraryLoadingLabel->setAlignment(Qt::AlignCenter);
    libraryLoadingInfoLabel->setProperty("cssClass", "libraryLoadingSpinnerText");
    libraryLoadingInfoLabel->setAlignment(Qt::AlignCenter);
    // ui->libraryGrid->addWidget(libraryLoadingLabel, 0, 0, 21, 12);
    // ui->libraryGrid->addWidget(libraryLoadingInfoLabel, 0, 0, 21, 12);
    libraryLoadingLabel->hide();
    libraryLoadingInfoLabel->hide();

    // Handle all library list and action buttons
    setupLibraryGrid(ui->libraryGrid);

    thumbCaptureTime = 35000;
    libraryViewGroup = new QActionGroup(this);
    libraryViewGroup->addAction(ui->actionList);
    libraryViewGroup->addAction(ui->actionThumbnail);

    QMenu* submenuSize = ui->menuView->addMenu( "Size" );
    submenuSize->setObjectName("sizeMenu");
    libraryThumbSizeGroup = new QActionGroup(submenuSize);
    action75_Size = submenuSize->addAction( "75" );
    action75_Size->setCheckable(true);
    action100_Size = submenuSize->addAction( "100" );
    action100_Size->setCheckable(true);
    action125_Size = submenuSize->addAction( "125" );
    action125_Size->setCheckable(true);
    action150_Size = submenuSize->addAction( "150" );
    action150_Size->setCheckable(true);
    action175_Size = submenuSize->addAction( "175" );
    action175_Size->setCheckable(true);
    action200_Size = submenuSize->addAction( "200" );
    action200_Size->setCheckable(true);
    actionCustom_Size = submenuSize->addAction( tr("Custom") );
    actionCustom_Size->setCheckable(true);
    libraryThumbSizeGroup->addAction(action75_Size);
    libraryThumbSizeGroup->addAction(action100_Size);
    libraryThumbSizeGroup->addAction(action125_Size);
    libraryThumbSizeGroup->addAction(action150_Size);
    libraryThumbSizeGroup->addAction(action175_Size);
    libraryThumbSizeGroup->addAction(action200_Size);
    libraryThumbSizeGroup->addAction(actionCustom_Size);

    updateThumbSizeUI(SettingsHandler::getThumbSize());

    QMenu* submenuSort = ui->menuView->addMenu( "Sort" );
    submenuSort->setObjectName("sortMenu");
    librarySortGroup = new QActionGroup(submenuSort);
    actionNameAsc_Sort = submenuSort->addAction( tr("Name (Asc)") );
    actionNameAsc_Sort->setCheckable(true);
    actionNameDesc_Sort = submenuSort->addAction( tr("Name (Desc)") );
    actionNameDesc_Sort->setCheckable(true);
    actionRandom_Sort = submenuSort->addAction( tr("Random") );
    actionRandom_Sort->setCheckable(true);
    actionCreatedAsc_Sort = submenuSort->addAction( tr("Created (Asc)") );
    actionCreatedAsc_Sort->setCheckable(true);
    actionCreatedDesc_Sort = submenuSort->addAction( tr("Created (Desc)") );
    actionCreatedDesc_Sort->setCheckable(true);
    actionAddedAsc_Sort = submenuSort->addAction( tr("Added (Asc)") );
    actionAddedAsc_Sort->setCheckable(true);
    actionAddedDesc_Sort = submenuSort->addAction( tr("Added (Desc)") );
    actionAddedDesc_Sort->setCheckable(true);
    actionTypeAsc_Sort = submenuSort->addAction( tr("Type (Asc)") );
    actionTypeAsc_Sort->setCheckable(true);
    actionTypeDesc_Sort = submenuSort->addAction( tr("Type (Desc)") );
    actionTypeDesc_Sort->setCheckable(true);
    librarySortGroup->addAction(actionNameAsc_Sort);
    librarySortGroup->addAction(actionNameDesc_Sort);
    librarySortGroup->addAction(actionRandom_Sort);
    librarySortGroup->addAction(actionCreatedAsc_Sort);
    librarySortGroup->addAction(actionCreatedDesc_Sort);
    librarySortGroup->addAction(actionAddedAsc_Sort);
    librarySortGroup->addAction(actionAddedDesc_Sort);
    librarySortGroup->addAction(actionTypeAsc_Sort);
    librarySortGroup->addAction(actionTypeDesc_Sort);

    updateLibrarySortUI(SettingsHandler::getLibrarySortMode());

    if (SettingsHandler::getLibraryView() == LibraryView::List)
    {
        ui->actionList->setChecked(true);
    }
    else
    {
        ui->actionThumbnail->setChecked(true);
    }

    auto splitterSizes = XTPSettings::getMainWindowSplitterPos();
    if (splitterSizes.count() > 0)
        ui->mainFrameSplitter->setSizes(splitterSizes);

    auto sizes = ui->mainFrameSplitter->sizes();

    connect(SettingsHandler::instance(), &SettingsHandler::messageSend, this, &MainWindow::on_settingsMessageReceive);
    connect(SettingsHandler::instance(), &SettingsHandler::tagsChanged, this, &MainWindow::setupTagsPopup);

    connect(ui->mainFrameSplitter, &QSplitter::splitterMoved, this, &MainWindow::on_mainwindow_splitterMove);
    connect(backLibraryButton, &QPushButton::clicked, this, &MainWindow::backToMainLibrary);
    connect(randomizeLibraryButton, &QPushButton::clicked, this, &MainWindow::on_actionRandom_triggered);
    connect(windowedLibraryButton, &QPushButton::clicked, this, &MainWindow::onLibraryWindowed_Clicked);
    connect(savePlaylistButton, &QPushButton::clicked, this, &MainWindow::savePlaylist);
    connect(editPlaylistButton, &QPushButton::clicked, this, &MainWindow::editPlaylist);
    connect(cancelEditPlaylistButton, &QPushButton::clicked, this, &MainWindow::cancelEditPlaylist);

    connect(libraryWindow, &LibraryWindow::closeWindow, this, &MainWindow::onLibraryWindowed_Closed);

    connect(m_xtengine->connectionHandler(), &ConnectionHandler::inputConnectionChange, this, &MainWindow::on_input_device_connectionChanged);
    connect(m_xtengine->connectionHandler(), &ConnectionHandler::outputConnectionChange, this, &MainWindow::on_output_device_connectionChanged);
    connect(m_xtengine->connectionHandler(), &ConnectionHandler::gamepadConnectionChange, this, &MainWindow::on_gamepad_connectionChanged);
    connect(m_xtengine->connectionHandler(), &ConnectionHandler::outputConnectionChange, _xSettings, &SettingsDialog::on_output_device_connectionChanged);
    connect(m_xtengine->connectionHandler(), &ConnectionHandler::inputConnectionChange, _xSettings, &SettingsDialog::on_input_device_connectionChanged);
    connect(m_xtengine->connectionHandler(), &ConnectionHandler::gamepadConnectionChange, _xSettings, &SettingsDialog::on_gamepad_connectionChanged);

    connect(retryConnectionButton, &QPushButton::clicked, this, [this](bool checked){
        m_xtengine->connectionHandler()->initOutputConnection(SettingsHandler::getSelectedOutputDevice());
    });
    connect(deoRetryConnectionButton, &QPushButton::clicked, this, [this](bool checked) {
        m_xtengine->connectionHandler()->initInputConnection(SettingsHandler::getSelectedInputDevice());
    });
    connect(m_xtengine->settingsActionHandler(), &SettingsActionHandler::actionExecuted, this, &MainWindow::mediaAction);

    connect(_xSettings, &SettingsDialog::TCodeHomeClicked, this, &MainWindow::deviceHome);
    connect(_xSettings, &SettingsDialog::onOpenWelcomeDialog, this, &MainWindow::openWelcomeDialog);
    connect(_xSettings, &SettingsDialog::updateLibrary, m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::libraryChange);
    connect(_xSettings, &SettingsDialog::disableHeatmapToggled, _playerControlsFrame, &PlayerControls::on_heatmapToggled);
    connect(_xSettings, &SettingsDialog::cleanUpThumbsDirectory, m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::cleanGlobalThumbDirectory);
    connect(_xSettings, &SettingsDialog::retryFailedThumbs, this, [this]() {
        if(!m_xtengine->mediaLibraryHandler()->retryFailedThumbs())
        {
            DialogHandler::MessageBox(this, tr("Thumb retry cannot be run while the media is loading or another process is running"), XLogLevel::Warning);
            _xSettings->onRetryThumbsStopped();
        }
    });
    connect(_xSettings, &SettingsDialog::messageSend, this, &MainWindow::on_settingsMessageReceive);

    connect(m_xtengine->syncHandler(), &SyncHandler::channelPositionChange, _xSettings, &SettingsDialog::setAxisProgressBar, Qt::QueuedConnection);
    connect(m_xtengine->syncHandler(), &SyncHandler::funscriptEnded, _xSettings, &SettingsDialog::resetAxisProgressBars, Qt::QueuedConnection);

    connect(m_xtengine->syncHandler(),  &SyncHandler::funscriptStandaloneDurationChanged, this, [this](qint64 value) {
        _playerControlsFrame->setDuration(value);
        auto item = XMediaStateHandler::getPlaying();
        if(item)
            processMetaData(*item);
    }, Qt::QueuedConnection);
    connect(m_xtengine->syncHandler(), &SyncHandler::funscriptLoaded, this, [this](QString funscriptPath) {
        // Generate first load moneyshot based off heatmap if not already set.
        auto funscript = m_xtengine->syncHandler()->getFunscript();
        if(funscript)
        {
            _playerControlsFrame->setActions(funscript->actions);
        }
        else
            _playerControlsFrame->clearActions();
    });

    _xSettings->init(m_xtengine->mediaLibraryHandler(), videoHandler, m_xtengine->connectionHandler());

    //connect(this, &MainWindow::libraryIconResized, this, &MainWindow::libraryListSetIconSize);

    connect(ui->actionReload_library, &QAction::triggered, m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::loadLibraryAsync);
    connect(ui->actionFix_offset_1024, &QAction::triggered, this, [this]() {
        if(m_xtengine->mediaLibraryHandler()->isMetadataProcessing()) {
            DialogHandler::MessageBox(libraryList, tr("Please wait for metadata process to complete!"), XLogLevel::Warning);
            return;
        }
        QMessageBox::StandardButton reply;
        reply = QMessageBox::question(this, tr("Warning!"), tr("This will go through all media items and\nset offsets that are equal to 1024 to 0.\n\nContinue?"),
                                      QMessageBox::Yes|QMessageBox::No);
        if (reply == QMessageBox::Yes)
            m_xtengine->mediaLibraryHandler()->startMetadata1024Cleanup();
    });
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::noLibraryFound, this, &MainWindow::onNoLibraryFound);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::libraryNotFound, this, &MainWindow::onLibraryNotFound);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::libraryLoaded, this, &MainWindow::onSetLibraryLoaded);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::libraryStopped, this, &MainWindow::onSetLibraryStopped);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::libraryLoadingStatus, this, &MainWindow::onLibraryLoadingStatusChange);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::libraryLoading, this, &MainWindow::onSetLibraryLoading);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::prepareLibraryLoad, this, &MainWindow::onPrepareLibraryLoad);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::backgroundProcessStateChange, this,  &MainWindow::setLoadingStatus);

    connect(action75_Size, &QAction::triggered, this, &MainWindow::on_action75_triggered);
    connect(action100_Size, &QAction::triggered, this, &MainWindow::on_action100_triggered);
    connect(action125_Size, &QAction::triggered, this, &MainWindow::on_action125_triggered);
    connect(action150_Size, &QAction::triggered, this, &MainWindow::on_action150_triggered);
    connect(action175_Size, &QAction::triggered, this, &MainWindow::on_action175_triggered);
    connect(action200_Size, &QAction::triggered, this, &MainWindow::on_action200_triggered);
    connect(actionCustom_Size, &QAction::triggered, this, &MainWindow::on_actionCustom_triggered);

    connect(actionNameAsc_Sort, &QAction::triggered, this, &MainWindow::on_actionNameAsc_triggered);
    connect(actionNameDesc_Sort, &QAction::triggered, this, &MainWindow::on_actionNameDesc_triggered);
    connect(actionRandom_Sort, &QAction::triggered, this, &MainWindow::on_actionRandom_triggered);
    connect(actionCreatedAsc_Sort, &QAction::triggered, this, &MainWindow::on_actionCreatedAsc_triggered);
    connect(actionCreatedDesc_Sort, &QAction::triggered, this, &MainWindow::on_actionCreatedDesc_triggered);
    connect(actionAddedAsc_Sort, &QAction::triggered, this, &MainWindow::on_actionAddedAsc_triggered);
    connect(actionAddedDesc_Sort, &QAction::triggered, this, &MainWindow::on_actionAddedDesc_triggered);
    connect(actionTypeAsc_Sort, &QAction::triggered, this, &MainWindow::on_actionTypeAsc_triggered);
    connect(actionTypeDesc_Sort, &QAction::triggered, this, &MainWindow::on_actionTypeDesc_triggered);

    connect(m_xtengine->syncHandler(), &SyncHandler::funscriptPositionChanged, this, &MainWindow::on_media_positionChanged, Qt::QueuedConnection);
    connect(m_xtengine->syncHandler(), &SyncHandler::funscriptStatusChanged, this, &MainWindow::on_media_statusChanged, Qt::QueuedConnection);
    connect(m_xtengine->syncHandler(), &SyncHandler::funscriptStarted, this, &MainWindow::on_standaloneFunscript_start, Qt::QueuedConnection);
    connect(m_xtengine->syncHandler(), &SyncHandler::funscriptStopped, this, &MainWindow::on_standaloneFunscript_stop, Qt::QueuedConnection);
    connect(m_xtengine->syncHandler(), &SyncHandler::funscriptSearchResult, this, &MainWindow::onFunscriptSearchResult);

    connect(videoHandler, &VideoHandler::positionChanged, this, &MainWindow::on_media_positionChanged, Qt::QueuedConnection);
    connect(videoHandler, &VideoHandler::positionChanged, this, [this](qint64 position) {
        XMediaStateHandler::updateDuration(videoHandler->file(), position, videoHandler->duration());
    });
    connect(videoHandler, &VideoHandler::mediaStatusChanged, this, &MainWindow::on_media_statusChanged, Qt::QueuedConnection);
    connect(videoHandler, &VideoHandler::started, this, &MainWindow::on_media_start, Qt::QueuedConnection);
    connect(videoHandler, &VideoHandler::stopped, this, &MainWindow::on_media_stop, Qt::QueuedConnection);
    connect(videoHandler, &VideoHandler::togglePaused, this, &MainWindow::on_togglePaused);
    connect(videoHandler, &VideoHandler::doubleClicked, this, &MainWindow::media_double_click_event);
    connect(videoHandler, &VideoHandler::singleClicked, this, &MainWindow::media_single_click_event);
    connect(videoHandler, &VideoHandler::keyPressed, this, &MainWindow::on_key_press);
    connect(videoHandler, &VideoHandler::keyReleased, this, &MainWindow::on_key_press);
    connect(videoHandler, &VideoHandler::togglePaused, this, [this](bool paused) {
        if(paused)
            m_xtengine->connectionHandler()->stopOutputConnection();
    });
    connect(videoHandler, &VideoHandler::stopped, this, [this]() {
        m_xtengine->connectionHandler()->stopOutputConnection();
    });
    connect(videoHandler, &VideoHandler::durationChange, this, [this](qint64 value) {
        //m_heatmap->drawPixmapAsync(_playerControlsFrame->width(), 25, m_xtengine->syncHandler()->getFunscriptHandler(), value);
        _playerControlsFrame->setDuration(value);
        auto item = XMediaStateHandler::getPlaying();
        if(item)
            processMetaData(*item);
    });

    connect(_playerControlsFrame, &PlayerControls::seekSliderMoved, this, &MainWindow::on_timeline_currentTimeMove);
    connect(_playerControlsFrame, &PlayerControls::seekSliderHover, this, &MainWindow::on_seekslider_hover );
    connect(_playerControlsFrame, &PlayerControls::seekSliderLeave, this, &MainWindow::on_seekslider_leave );
    connect(_playerControlsFrame, &PlayerControls::volumeChanged, this, &MainWindow::on_VolumeSlider_valueChanged);
    connect(_playerControlsFrame, &PlayerControls::loopButtonToggled, this, &MainWindow::on_loopToggleButton_toggled);
    connect(_playerControlsFrame, &PlayerControls::muteChanged, this, &MainWindow::on_MuteBtn_toggled);
    connect(_playerControlsFrame, &PlayerControls::fullscreenToggled, this, &MainWindow::on_fullScreenBtn_clicked);
    connect(_playerControlsFrame, &PlayerControls::settingsClicked, this, &MainWindow::on_settingsButton_clicked);
    connect(_playerControlsFrame, &PlayerControls::playClicked, this, &MainWindow::on_PlayBtn_clicked);
    connect(_playerControlsFrame, &PlayerControls::stopClicked, this, &MainWindow::stopMedia);
    connect(_playerControlsFrame, &PlayerControls::skipForward, this, &MainWindow::on_skipForwardButton_clicked);
    connect(_playerControlsFrame, &PlayerControls::skipToMoneyShot, this, [this]() {
        MediaActions actions;
        m_xtengine->settingsActionHandler()->media_action(actions.SkipToMoneyShot);
    });
    connect(_playerControlsFrame, &PlayerControls::skipToNextAction, this, [this]() {
        MediaActions actions;
        m_xtengine->settingsActionHandler()->media_action(actions.SkipToAction);
    });
    connect(_playerControlsFrame, &PlayerControls::skipBack, this, &MainWindow::on_skipBackButton_clicked);
    connect(_playerControlsFrame, &PlayerControls::alternateFunscriptSelected, this, [this](ScriptInfo script) {
        m_xtengine->syncHandler()->swap(script);
    });
    connect(_playerControlsFrame, &PlayerControls::playbackSpeedValueChanged, this, [this](qreal value) {
        XMediaStateHandler::setPlaybackSpeed(value);
        videoHandler->setSpeed(value);
    });
    connect(_playerControlsFrame, &PlayerControls::subtitleChanged, videoHandler, &VideoHandler::setSubtitleTrack);
    connect(_playerControlsFrame, &PlayerControls::editMetadataClicked, this, &MainWindow::openEditMetadataDialog);

    connect(this, &MainWindow::keyPressed, this, &MainWindow::on_key_press);
    connect(this, &MainWindow::keyReleased, this, &MainWindow::on_key_press);
    connect(this, &MainWindow::change, this, &MainWindow::on_mainwindow_change);
    connect(this, &MainWindow::playVideo, this, &MainWindow::on_playVideo);
    connect(this, &MainWindow::stopAndPlayVideo, this, &MainWindow::stopAndPlayMedia);
    connect(this, &MainWindow::playlistLoaded, this, &MainWindow::onPlaylistLoaded);
    connect(this, &MainWindow::backFromPlaylistLoaded, this, &MainWindow::onBackFromPlaylistLoaded);
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::cleanUpThumbsFinished, this, [this]() {
        ui->statusbar->clearMessage();
        _xSettings->onCleanUpThumbsDirectoryComplete();
        //DialogHandler::MessageBox(this, tr("Thumb cleanup finished"), XLogLevel::Information);

    });
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::cleanUpThumbsFailed, this, [this]() {

        ui->statusbar->showMessage(tr("Cleaning thumbs failed..."), 60);
        _xSettings->onCleanUpThumbsDirectoryStopped();
        DialogHandler::MessageBox(this, tr("Thumb cleanup cannot be run while the media is loading or thumb process is running"), XLogLevel::Warning);

    });
    connect(m_xtengine->mediaLibraryHandler(), &MediaLibraryHandler::thumbProcessEnd, this, [this]() {
        // thumbProcessEnd also fires after the automatic post-library-load
        // thumb pass -- only update the retry UI when a retry was started.
        if(!_xSettings->isRetryThumbsRunning())
            return;
        ui->statusbar->clearMessage();
        _xSettings->onRetryThumbsComplete();
    });
    connect(this, &MainWindow::backgroundProcessStateChange, this,  &MainWindow::setLoadingStatus);


    //    connect(this, &MainWindow::setLoading, this, &MainWindow::on_setLoading);
    //connect(videoHandler, &VideoHandler::mouseEnter, this, &MainWindow::on_video_mouse_enter);

    connect(libraryList, &XLibraryList::customContextMenuRequested, this, &MainWindow::onLibraryList_ContextMenuRequested);
    connect(libraryList, &XLibraryList::doubleClicked, this, &MainWindow::on_LibraryList_itemDoubleClicked);
    connect(libraryList, &XLibraryList::clicked, this, &MainWindow::on_LibraryList_itemClicked);
    connect(libraryList, &XLibraryList::keyPressed, this, &MainWindow::on_key_press);
    connect(libraryList, &XLibraryList::keyReleased, this, &MainWindow::on_key_press);


    connect(QApplication::instance(), &QCoreApplication::aboutToQuit, this, &MainWindow::onAboutToQuit);

    loadingSplash->showMessage(fullVersion + tr("\nSetting user styles..."), Qt::AlignBottom, Qt::white);
    loadTheme(XTPSettings::getSelectedTheme());

    setFocus();
    _defaultAppSize = this->size();
    _appSize = _defaultAppSize;
    _appPos = this->pos();

    changeLibraryDisplayMode(SettingsHandler::getLibraryView());
    loadingSplash->showMessage(fullVersion + tr("\nInitialize engine..."), Qt::AlignBottom, Qt::white);
    m_xtengine->init();

    // http initialized in engine.init
    if(SettingsHandler::getEnableHttpServer()) {
        connect(m_xtengine->httpHandler(), &HttpHandler::error, this, [this](QString error) {
            DialogHandler::MessageBox(this, error, XLogLevel::Critical);
        });
        connect(m_xtengine->httpHandler(), &HttpHandler::connectInputDevice, _xSettings, &SettingsDialog::on_xtpWeb_initInputDevice);
        connect(m_xtengine->httpHandler(), &HttpHandler::connectOutputDevice, _xSettings, &SettingsDialog::on_xtpWeb_initOutputDevice);
    }
//    QScreen *screen = this->screen();
//    QSize screenSize = screen->size();
//    auto minHeight = round(screenSize.height() * .06f);
//    _playerControlsFrame->setMinimumHeight(minHeight);
//    _controlsHomePlaceHolderFrame->setMinimumHeight(minHeight);
//    _playerControlsFrame->setMaximumHeight(minHeight);
//    _controlsHomePlaceHolderFrame->setMaximumHeight(minHeight);

    loadingSplash->showMessage(fullVersion + tr("\nStarting Application..."), Qt::AlignBottom, Qt::white);
    loadingSplash->finish(this);
    if(!SettingsHandler::getHideWelcomeScreen())
    {
        QTimer::singleShot(500, [this](){
            openWelcomeDialog();
        });
    } else {
        QStringList currentLibraries = SettingsHandler::mediaLibrarySettings->get(LibraryType::MAIN);
        if(currentLibraries.empty())
            on_actionSelect_library_triggered();
    }
    SettingsHandler::systemReady();
}

MainWindow::~MainWindow()
{
}
void MainWindow::showEvent(QShowEvent* event) {
    XTPSettings::resetWindowSize();
    if(XTPSettings::getRememberWindowsSettings()) {
        auto pos = XTPSettings::getXWindowPosition();
        if(!pos.isNull()) {
            move(pos);
        }
        auto size = XTPSettings::getXWindowSize();
        if(!size.isNull()) {
            resize(size);
        }
        if(XTPSettings::getLibraryWindowOpen()) {
            onLibraryWindowed_Clicked();
        }
    }

    _windowInitialized = true;
}

void MainWindow::on_settingsMessageReceive(QString message, XLogLevel logLevel) {
    DialogHandler::MessageBox(this, message, logLevel);
}
void MainWindow::onPasswordIncorrect()
{
    if(_isPasswordIncorrect)
        QApplication::quit();
}
void MainWindow::onAboutToQuit()
{
    LogHandler::Info("XTPlayer about to quit");
    XTPSettings::setLibraryWindowOpen(_libraryDockMode);
    closeWelcomeDialog();
    auto item = XMediaStateHandler::getPlaying();
    if(item)
        updateMetaData(item);
    XTPSettings::save();
    loadingLibraryStop = true;
    _waitForStopFutureCancel = true;
    _mediaStopped = true;
    _xSettings->dispose();
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    // This function repeatedly call for those QObjects
    // which have installed eventFilter (Step 2)
//    if (obj == (QObject*)playerControlsPlaceHolder) {
//        if (event->type() == QEvent::Enter)
//        {
//            showControls();
//        }
//        else if(event->type() == QEvent::Leave)
//        {
//            hideControls();
//        }
//        return true;
//    }
//    else if (obj == (QObject*)playerLibraryPlaceHolder) {
//        if (event->type() == QEvent::Enter)
//        {
//            showLibrary();
//        }
//        else if(event->type() == QEvent::Leave)
//        {
//            hideLibrary();
//        }
//        return true;
//    }
//    else
//    {
        // pass the event on to the parent class
        return QWidget::eventFilter(obj, event);
//    }
}


void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    if(_windowInitialized)
        XTPSettings::setXWindowSize(event->size());
}
void MainWindow::moveEvent(QMoveEvent* event) {
    QMainWindow::moveEvent(event);
    if(_windowInitialized)
        XTPSettings::setXWindowPosition(event->pos());
}

void MainWindow::on_key_press(QKeyEvent * event)
{
    MediaActions mediaActions;
    auto keyActions = SettingsHandler::getKeyboardKeyActionList(event->key(), event->modifiers());
    QVector<ChannelValueModel> channelValues;
    foreach(auto action, keyActions) {
        if (!mediaActions.Values.contains(action) && !MediaActions::HasOtherAction(action)) {
            //auto channel = TCodeChannelLookup::getChannel(action);
            float value = event->type() == QKeyEvent::KeyRelease ? 0.0f : 1.0f;
//            if(event->type() == QKeyEvent::KeyRelease) {
//                if(channel.Type == AxisType::Range || channel.Type == AxisType::Switch) {
//                    value = -1.0f;
//                } else if(channel.Type == AxisType::HalfRange) {
//                    value = 0.0f;
//                }
//            }
            m_xtengine->tcodeFactory()->calculate(action, value, channelValues);
        }
        else {
            if(event->type() == QKeyEvent::KeyRelease)
                continue;
            m_xtengine->settingsActionHandler()->media_action(action);
        }
    }
    if(channelValues.length() > 0) {
        QString currentTCode = m_xtengine->tcodeFactory()->formatTCode(&channelValues);
        if (_lastKeyboardTCode != currentTCode)
        {
            _lastKeyboardTCode = currentTCode;
            on_sendTCode(currentTCode);
        }
    }
}
/**
 * @brief MainWindow::mediaAction Called from SettingsActionHandler::actionExecuted signal.
 * @param action the NediaAction value executed
 * @param actionText the speech text
 */
void MainWindow::mediaAction(QString action, QString actionText)
{
    MediaActions actions;
    if (action == actions.TogglePause)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying())
        {
            videoHandler->togglePause();
            //m_xtengine->syncHandler()->setPause(videoHandler->isPaused());
        }
//        else if(SettingsHandler::getDeoEnabled() && _xSettings->getDeoHandler()->isConnected())
//        {
//            //_xSettings->getDeoHandler()->togglePause();
//        }
        else if(m_xtengine->syncHandler()->isPlayingStandAlone())
        {
            m_xtengine->syncHandler()->togglePause();
        }
        else
        {
            on_PlayBtn_clicked();
        }
    }
    else if(action == actions.FullScreen)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying())
            toggleFullScreen();
    }
    else if(action == actions.Mute)
    {
        on_MuteBtn_toggled(!videoHandler->isMute());
    }
    else if(action == actions.Stop)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying() || m_xtengine->syncHandler()->isPlayingStandAlone())
            stopMedia();
    }
     else if(action == actions.Next)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying() || m_xtengine->syncHandler()->isPlayingStandAlone())
            skipForward();
    }
    else if(action == actions.Back)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying() || m_xtengine->syncHandler()->isPlayingStandAlone())
            skipBack();
    }
    else if(action == actions.VolumeUp)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying())
            _playerControlsFrame->IncreaseVolume();
    }
    else if(action == actions.VolumeDown)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying())
            _playerControlsFrame->DecreaseVolume();
    }
    else if(action == actions.Loop)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying() || m_xtengine->syncHandler()->isPlayingStandAlone())
            _playerControlsFrame->toggleLoop(mediaDuration(), mediaPosition());
    }
    else if(action == actions.Rewind)
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying() || m_xtengine->syncHandler()->isPlayingStandAlone())
            rewind();
    }
    else if(action == actions.FastForward )
    {
        if (videoHandler->isPaused() || videoHandler->isPlaying() || m_xtengine->syncHandler()->isPlayingStandAlone())
            fastForward();
    }
    else if (action == actions.SkipToMoneyShot)
    {
        skipToMoneyShot();
    }
    else if (action == actions.SkipToAction)
    {
        skipToNextAction();
    }
    else if(MediaActions::HasOtherAction(action, ActionType::CHANNEL_PROFILE)) {
        onText_to_speech(actionText);
    }
    else if(action == actions.AltFunscriptNext)
    {
        if(_playerControlsFrame->alternateFunscriptNext())
            onText_to_speech("Next alt funscript");
    }
    else if(action == actions.AltFunscriptPrev)
    {
        if(_playerControlsFrame->alternateFunscriptPrev())
            onText_to_speech("Previous alt funscript");
    }
    else
    {
        onText_to_speech(actionText);
    }
}

void MainWindow::onText_to_speech(QString message) {
    if(!message.isEmpty()) {
        if(!SettingsHandler::getDisableSpeechToText())
            textToSpeech->say(message);
        if(SettingsHandler::getEnableHttpServer())
            m_xtengine->httpHandler()->sendWebSocketTextMessage("textToSpeech", message);
    }
}

void MainWindow::deviceHome()
{
    m_xtengine->connectionHandler()->sendTCode(m_xtengine->tcodeHandler()->getAllHome());
}
void MainWindow::deviceSwitchedHome()
{
    m_xtengine->connectionHandler()->sendTCode(m_xtengine->tcodeHandler()->getSwitchedHome());
}

void MainWindow::on_mainwindow_splitterMove(int pos, int index)
{
    XTPSettings::setMainWindowSplitterPos(ui->mainFrameSplitter->sizes());
}

void MainWindow::setupLibraryGrid(QGridLayout* layout) {
    layout->addWidget(libraryList, 1, 0, 20, 12);
    layout->addWidget(backLibraryButton, 0, 0);
    layout->addWidget(randomizeLibraryButton, 0, ui->libraryGrid->columnCount() - 2);
    layout->addWidget(windowedLibraryButton, 0, ui->libraryGrid->columnCount() - 1);
    layout->addWidget(cancelEditPlaylistButton, 0, ui->libraryGrid->columnCount() - 2);
    layout->addWidget(editPlaylistButton, 0, ui->libraryGrid->columnCount() - 2);
    layout->addWidget(savePlaylistButton, 0, ui->libraryGrid->columnCount() - 3);
    layout->addWidget(libraryFilterLineEdit, 0, 0, 1, ui->libraryGrid->columnCount() - 5);
    layout->addWidget(libraryFilterTagsButton, 0, 7);
    layout->addWidget(libraryFilterLineEditClear, 0, 8);
    layout->addWidget(libraryLoadingLabel, 0, 0, 21, 12);
    layout->addWidget(libraryLoadingInfoLabel, 0, 0, 21, 12);
}

void MainWindow::setupTagsPopup()
{
    QLayoutItem* item;
    while ( ( item = libraryFilterTagsPopup->layout()->takeAt( 0 ) ) != NULL )
    {
        delete item->widget();
        delete item;
    }
    QCheckBox* checkboxOR = new QCheckBox(libraryFilterTagsPopup);
    checkboxOR->setText(tr("OR"));
    checkboxOR->setStyleSheet("border-bottom:2px solid black");
    connect(checkboxOR, &QCheckBox::clicked, this, [this](bool checked){
        _librarySortFilterProxyModel->onTagFilterOptionChanged(checked);
    });
    libraryFilterTagsPopup->layout()->addWidget(checkboxOR);
    QStringList tags = SettingsHandler::getTags();
    foreach (QString tag, tags) {
        QCheckBox* checkbox = new QCheckBox(libraryFilterTagsPopup);
        checkbox->setText(tag);
        checkbox->setProperty("value", tag);
        connect(checkbox, &QCheckBox::clicked, this, [this, checkbox](bool checked){
            _librarySortFilterProxyModel->onTagFilterChanged(checked, checkbox->text());
            libraryFilterLineEditClear->setEnabled(!libraryFilterLineEdit->text().isEmpty() || _librarySortFilterProxyModel->hasTags());
        });
        libraryFilterTagsPopup->layout()->addWidget(checkbox);
    }

}

void MainWindow::setLoadingStatus(QString message, float percentage)
{
    if(percentage > -1) {
        auto format = message +": "+QString::number(percentage) + "%";
//        LogHandler::Debug("[MainWindow::setLoadingStatus] " + format);
        if(backgroundProcessingStatusProgress->isHidden())
            backgroundProcessingStatusProgress->show();
        // backgroundProcessingStatusLabel->setText(message +": "+percentageString + "%");
        backgroundProcessingStatusLabel->setText("");
        backgroundProcessingStatusProgress->setValue(percentage);
        backgroundProcessingStatusProgress->setFormat(format);
    } else {
        LogHandler::Debug("[MainWindow::setLoadingStatus] end");
        backgroundProcessingStatusProgress->hide();
        backgroundProcessingStatusLabel->setText(message);
    }
}
void MainWindow::onLibraryWindowed_Clicked()
{
    _libraryDockMode = true;

    setupLibraryGrid((QGridLayout*)libraryWindow->layout());

    libraryList->setParent(libraryWindow);
    windowedLibraryButton->hide();
    ui->libraryFrame->hide();
    libraryWindow->show();
    if(SettingsHandler::getLibrarySortMode() != LibrarySortMode::RANDOM)
        randomizeLibraryButton->hide();
     else if(!isPlaylistMode())
        randomizeLibraryButton->show();

    if(isPlaylistMode())
    {
        backLibraryButton->show();
        if(_editPlaylistMode)
        {
            savePlaylistButton->show();
            editPlaylistButton->hide();
            cancelEditPlaylistButton->show();
        }
        else
        {
            savePlaylistButton->hide();
            editPlaylistButton->show();
            cancelEditPlaylistButton->hide();
        }
    }
    else
    {
        backLibraryButton->hide();
        savePlaylistButton->hide();
        editPlaylistButton->hide();
    }
}

void MainWindow::onLibraryWindowed_Closed()
{
    libraryList->setParent(this);

    if(videoHandler->isFullScreen()) {
        videoHandler->placeLibraryList();
        setupLibraryGrid(videoHandler->libraryListLayout());
        windowedLibraryButton->setHidden(true);
    } else {
        ui->libraryGrid->addWidget(libraryList, 1, 0, 20, 12);
        setupLibraryGrid(ui->libraryGrid);
        windowedLibraryButton->setHidden(false);
    }


    windowedLibraryButton->show();
    ui->libraryFrame->show();
    if(SettingsHandler::getLibrarySortMode() != LibrarySortMode::RANDOM)
        randomizeLibraryButton->hide();
    else if(!isPlaylistMode())
        randomizeLibraryButton->show();

    if(isPlaylistMode())
    {
        backLibraryButton->show();
        if(_editPlaylistMode)
        {
            savePlaylistButton->show();
            editPlaylistButton->hide();
            cancelEditPlaylistButton->show();
        }
        else
        {
            savePlaylistButton->hide();
            editPlaylistButton->show();
            cancelEditPlaylistButton->hide();
        }
    }
    else
        backLibraryButton->hide();
    _libraryDockMode = false;
}

void MainWindow::onLibraryList_ContextMenuRequested(const QPoint &pos)
{
    if (libraryList->count() > 0)
    {
        // Handle global position
        QPoint globalPos = libraryList->mapToGlobal(pos);

        // Create menu and insert some actions
        QMenu myMenu;

        LibraryListItem27 selectedFileListItem = libraryList->selectedItem();

        myMenu.addAction(tr("Play"), this, &MainWindow::playFileFromContextMenu);
        if(selectedFileListItem.type == LibraryListItemType::PlaylistInternal)
        {
            myMenu.addAction(tr("Open"), this, [this]()
            {
                LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
                loadPlaylistIntoLibrary(selectedFileListItem.nameNoExtension);
            });
            myMenu.addAction(tr("Rename..."), this, &MainWindow::renamePlaylist);
            myMenu.addAction(tr("Delete..."), this, [this, selectedFileListItem]() {

                QMessageBox::StandardButton reply;
                reply = QMessageBox::question(libraryList, tr("WARNING!"), tr("Are you sure you want to delete the playlist: ") + selectedFileListItem.nameNoExtension,
                                              QMessageBox::Yes|QMessageBox::No);
                if (reply == QMessageBox::Yes)
                {
                    deleteSelectedPlaylist();
                }
            });
        }
        if(selectedFileListItem.type != LibraryListItemType::PlaylistInternal)
        {
            if(isPlaylistMode())
            {
                QAction* action = myMenu.addAction(tr("Remove from playlist"), this, &MainWindow::removeFromPlaylist);
                connect(action, &QAction::hovered, this, &MainWindow::on_action_hover);
                action->setToolTip(tr("Remove this item from the playlist."));
            }
            if(selectedFileListItem.type != LibraryListItemType::FunscriptType)
            {
                QAction* action = myMenu.addAction(tr("Play with chosen funscript..."), this, &MainWindow::playFileWithCustomScript);
                connect(action, &QAction::hovered, this, &MainWindow::on_action_hover);
                action->setToolTip(tr("Choose a script to play with this media item"));
            }
            if(selectedFileListItem.type == LibraryListItemType::FunscriptType)
            {
                QAction* action = myMenu.addAction(tr("Play with chosen video..."), this, &MainWindow::playFileWithCustomMedia);
                connect(action, &QAction::hovered, this, &MainWindow::on_action_hover);
                action->setToolTip(tr("Choose a media item to play with this script"));
            }
            // Experimental
            //myMenu.addAction(tr("Play with audio sync (Experimental)"), this, &MainWindow::playFileWithAudioSync);
            if(!isPlaylistMode())
            {
                QMenu* subMenu = myMenu.addMenu(tr("Add to playlist"));
                subMenu->addAction(tr("New playlist..."), this, [this]()
                {
                    LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
                    QString playlist = getPlaylistName();
                    if(!playlist.isEmpty())
                        addSelectedLibraryItemToPlaylist(playlist, selectedFileListItem);
                });
                subMenu->addSeparator();
                auto playlists = SettingsHandler::getPlaylists();
                foreach(auto playlist, playlists.keys())
                {
                    subMenu->addAction(playlist, this, [this, playlist]()
                    {
                        LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
                        addSelectedLibraryItemToPlaylist(playlist, selectedFileListItem);
                    });
                }
            }
            if(selectedFileListItem.managedThumb && m_xtengine->mediaLibraryHandler()->isLibraryItemVideo(selectedFileListItem) && !isPlaylistMode()) {
                if(!selectedFileListItem.thumbFile.contains(".lock."))
                {
                    QAction* regenerateThumbAction = myMenu.addAction(tr("Regenerate thumbnail"), this, &MainWindow::regenerateThumbNail);
                    regenerateThumbAction->setToolTip(tr("Overwrites the current image file with a randomly chosen time."));
                    connect(regenerateThumbAction, &QAction::hovered, this, &MainWindow::on_action_hover);

                    auto playingID = XMediaStateHandler::getPlayingID();
                    QAction* thumbnailFromCurrent = myMenu.addAction(tr("Set thumbnail from current"), this, &MainWindow::setThumbNailFromCurrent);
                    bool isItemPlaying = !playingID.isEmpty() && playingID == selectedFileListItem.ID;
                    connect(thumbnailFromCurrent, &QAction::hovered, this, &MainWindow::on_action_hover);
                    thumbnailFromCurrent->setEnabled(isItemPlaying);
                    thumbnailFromCurrent->setToolTip(tr("Set the thumb from the current playing position.\nThis item must be playing or paused."));
                    // if(!playingID.isEmpty() && (videoHandler->isPlaying() || videoHandler->isPaused()))
                    // {
                    //     if(playingID == selectedFileListItem.ID)
                    //         myMenu.addAction(tr("Set thumbnail from current"), this, &MainWindow::setThumbNailFromCurrent);
                    // }
                    if(selectedFileListItem.thumbFileExists && selectedFileListItem.managedThumb) {
                        QAction* action = myMenu.addAction(tr("Lock thumb"), this, &MainWindow::lockThumb);

                        connect(action, &QAction::hovered, this, &MainWindow::on_action_hover);
                        action->setToolTip(tr("Lock the current thumb to prevent accidental over writes."));
                    }
                }
                else
                {
                    if(selectedFileListItem.thumbFileExists && selectedFileListItem.managedThumb) {
                        QAction* action = myMenu.addAction(tr("Unlock thumb"), this, &MainWindow::unlockThumb);
                        connect(action, &QAction::hovered, this, &MainWindow::on_action_hover);
                        action->setToolTip(tr("Unlock thumb for regeneration"));
                    }
                }
            }
            auto itemID = XMediaStateHandler::getPlayingID();
            QAction* moneyShotAction = myMenu.addAction(tr("Set moneyshot from current"), this, [this, selectedFileListItem] () {
                auto item = m_xtengine->mediaLibraryHandler()->findItemByID(selectedFileListItem.ID);
                SettingsHandler::instance()->setMoneyShot(*item, videoHandler->position());
            });
            moneyShotAction->setEnabled(itemID == selectedFileListItem.ID);
            connect(moneyShotAction, &QAction::hovered, this, &MainWindow::on_action_hover);
            moneyShotAction->setToolTip(tr("Sets the skip to moneyshot time to the current playing position.\nThis item must be playing or paused."));

    //        myMenu.addAction(tr("Add bookmark from current"), this, [this, selectedFileListItem] () {
    //            onAddBookmark(selectedFileListItem, "Book mark 1", videoHandler->position());
    //        });
            QAction* revealAction = myMenu.addAction(tr("Open media directory"), this, [this, selectedFileListItem] () {
                if(selectedFileListItem.path.isEmpty()) {
                    DialogHandler::MessageBox(libraryList, tr("Invalid media path."), XLogLevel::Critical);
                    return;
                }
                if(!QFile::exists(selectedFileListItem.path)) {
                    DialogHandler::MessageBox(libraryList, tr("Media does not exist."), XLogLevel::Critical);
                    return;
                }
                showInGraphicalShell(selectedFileListItem.path);
            });
            connect(revealAction, &QAction::hovered, this, &MainWindow::on_action_hover);
            revealAction->setToolTip(tr("Open the media item in the systems file explorer"));

            if(selectedFileListItem.thumbState == ThumbState::Ready &&
               (selectedFileListItem.type == LibraryListItemType::VR ||selectedFileListItem.type == LibraryListItemType::Video)) {
                QAction* revealThumbAction = myMenu.addAction(tr("Open thumb directory"), this, [this, selectedFileListItem] () {
                    if(selectedFileListItem.thumbFile.isEmpty()) {
                        DialogHandler::MessageBox(libraryList, tr("Invalid thumb path."), XLogLevel::Critical);
                        return;
                    }
                    if(!QFile::exists(selectedFileListItem.thumbFile)) {
                        DialogHandler::MessageBox(libraryList, tr("Thumb does not exist."), XLogLevel::Critical);
                        return;
                    }
                    showInGraphicalShell(selectedFileListItem.thumbFile);
                });

                connect(revealThumbAction, &QAction::hovered, this, &MainWindow::on_action_hover);
                revealThumbAction->setToolTip(tr("Open the thumb file in the systems file explorer"));
            }
            QAction* metadataAction = myMenu.addAction(tr("Properties"), this, [this, selectedFileListItem] () {
                if(m_xtengine->mediaLibraryHandler()->isMetadataProcessing()) {
                    DialogHandler::MessageBox(libraryList, tr("Please wait for metadata process to complete!"), XLogLevel::Warning);
                    return;
                }
                auto item = m_xtengine->mediaLibraryHandler()->findItemByReference(&selectedFileListItem);
                if(!item) {
                    DialogHandler::MessageBox(libraryList, tr("Could not find media item in current library"), XLogLevel::Critical);
                    return;
                }
                openEditMetadataDialog(item);
            });
            connect(metadataAction, &QAction::hovered, this, &MainWindow::on_action_hover);
            metadataAction->setToolTip(tr("Edit the media items metadata"));

            QAction* processMetadataAction = myMenu.addAction(tr("Process metadata"), this, [this, selectedFileListItem] () {
                if(!m_xtengine->mediaLibraryHandler()->metadataProcessing()) {
                    auto item = m_xtengine->mediaLibraryHandler()->findItemByReference(&selectedFileListItem);
                    if(!item) {
                        DialogHandler::MessageBox(libraryList, tr("Could not find media item in current library"), XLogLevel::Critical);
                        return;
                    }
                    m_xtengine->mediaLibraryHandler()->processMetadata(*item);
                } else {
                    DialogHandler::MessageBox(libraryList, tr("Please wait for metadata process to complete!"), XLogLevel::Warning);
                }
            });
            connect(processMetadataAction, &QAction::hovered, this, &MainWindow::on_action_hover);
            processMetadataAction->setToolTip(tr("Update the current media items metadata"));

            if(SettingsHandler::getEnableMediaManagement())
            {
                QAction* deleteMediaItemAction = myMenu.addAction(tr("Delete"), this, [this, selectedFileListItem]() {
                    QMessageBox box(FullScreenModalDialog::dialogParent(libraryList));
                    box.setWindowTitle(tr("WARNING!"));
                    box.setText(tr("Are you sure you want to delete the media item: ") + selectedFileListItem.nameNoExtension + tr("\nThis will delete the following items:\n\nAll funscripts\nThumbnails\nMetadata\n\nThis action cannot be undone!!"));
                    box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
                    FullScreenModalDialog::beginModal(&box);
                    auto reply = box.exec();
                    FullScreenModalDialog::endModal(&box);
                    if (reply == QMessageBox::Yes)
                    {
                        QStringList errors;
                        m_xtengine->mediaLibraryHandler()->deleteItem(selectedFileListItem.ID, errors);
                        if(!errors.empty())
                        {
                            DialogHandler::MessageBox(this, tr("There was an error deleting media item.\nError: ") + errors.join('\n'), XLogLevel::Critical);
                        }
                        if(isPlaylistMode())
                        {
                            MainWindow::removeFromPlaylist();
                        }
                    }
                });
                connect(deleteMediaItemAction, &QAction::hovered, this, &MainWindow::on_action_hover);
                QString tooltip = (isPlaylistMode() ? "Removes from playlist AND " : "");
                deleteMediaItemAction->setToolTip(tooltip + tr("Delete the media item and associated thumbs/scripts."));
            }
        }

        // Show context menu at handling position
        myMenu.exec(globalPos);
    }
}

void MainWindow::changeDeoFunscript()
{
    InputConnectionPacket playingPacket = m_xtengine->connectionHandler()->getSelectedInputConnection()->getCurrentPacket();
    if (playingPacket.path != nullptr)
    {
        QFileInfo videoFile(playingPacket.path);
        funscriptFileSelectorOpen = true;
        QString funscriptPath = QFileDialog::getOpenFileName(this, tr("Choose script for video: ") + videoFile.fileName(), SettingsHandler::mediaLibrarySettings->getLast(LibraryType::MAIN), "Script Files (*.funscript)");
        funscriptFileSelectorOpen = false;
        if (!funscriptPath.isEmpty())
        {
            SettingsHandler::setLinkedVRFunscript(playingPacket.path, funscriptPath);
            m_xtengine->syncHandler()->clear();
            SettingsHandler::SaveLinkedFunscripts();
        }
    }
    else
    {
        DialogHandler::MessageBox(this, tr("No script for current video or no video playing"), XLogLevel::Information);
    }
}

void MainWindow::openWelcomeDialog()
{
    _welcomeDialog = new WelcomeDialog(this);
    connect(_welcomeDialog, &WelcomeDialog::onClose, this, [this]() {
        QStringList currentLibraries = SettingsHandler::mediaLibrarySettings->get(LibraryType::MAIN);
        if(currentLibraries.empty())
            on_actionSelect_library_triggered();
        if(_welcomeDialog) {
            delete _welcomeDialog;
            _welcomeDialog = 0;
        }
    });
    _welcomeDialog->show();
    _welcomeDialog->raise();
    _welcomeDialog->activateWindow();
}
void MainWindow::closeWelcomeDialog()
{
    if(_welcomeDialog) {
        _welcomeDialog->close();
        delete _welcomeDialog;
        _welcomeDialog = 0;
    }
}
//void MainWindow::loadLibraryAsync()
//{
//    QString library = SettingsHandler::getSelectedLibrary();
//    QString vrLibrary = SettingsHandler::getVRLibrary();
//    if(library.isEmpty() && vrLibrary.isEmpty())
//    {
//        setLibraryLoading(false);
//        return;
//    }
//    if(!loadingLibraryFuture.isRunning())
//    {
//        emit libraryLoadingStatus(true, library.isEmpty() ? "Loading VR library..." : "Loading library...");
//        loadingLibraryFuture = QtConcurrent::run([this, library, vrLibrary]() {
//            on_load_library(library.isEmpty() ? vrLibrary : library, library.isEmpty());
//        });
//    }
//}


void MainWindow::onPrepareLibraryLoad()
{
    libraryList->setIconSize({SettingsHandler::getThumbSize(),SettingsHandler::getThumbSize()});
    ui->actionReload_library->setDisabled(true);
    ui->actionCleanMetadata->setDisabled(true);
    ui->actionUpdateMetadata->setDisabled(true);
    ui->actionFix_offset_1024->setDisabled(true);
    //ui->actionSelect_library->setDisabled(true);
    _playerControlsFrame->setDisabled(true);
}

void MainWindow::onNoLibraryFound()
{
    LogHandler::Error("No libraries stored in settings exists currently.");
}
void MainWindow::onLibraryNotFound(QStringList paths)
{
    LogHandler::Error("The following media libraries do not exist currently: "+ paths.join("\n"));
//    QMessageBox::StandardButton reply = QMessageBox::question(this, tr("ERROR!"), tr("The media library stored in settings does not exist anymore.\nChoose a new one now?"),
//                                  QMessageBox::Yes|QMessageBox::No);
//    if (reply == QMessageBox::Yes)
//    {
//        on_actionSelect_library_triggered();
//    }
}

void MainWindow::onSetLibraryLoading()
{
    LogHandler::Debug("onSetLibraryLoading");
    toggleLibraryLoading(true);
}
void MainWindow::toggleLibraryLoading(bool loading)
{
    if(loading)
    {
        libraryLoadingLabel->show();
        libraryLoadingLabel->raise();
        libraryLoadingMovie->start();
        libraryLoadingInfoLabel->show();
        libraryLoadingInfoLabel->raise();
    }
    else
    {
        libraryLoadingLabel->hide();
        libraryLoadingMovie->stop();
        libraryLoadingInfoLabel->hide();
        libraryLoadingInfoLabel->setText("");
    }
    libraryList->setVisible(!loading);
    _playerControlsFrame->setDisabled(loading);
    randomizeLibraryButton->setDisabled(loading);
    savePlaylistButton->setDisabled(loading);
    editPlaylistButton->setDisabled(loading);
    cancelEditPlaylistButton->setDisabled(loading);
    windowedLibraryButton->setDisabled(loading);
    libraryFilterLineEdit->setDisabled(loading);
    libraryFilterTagsButton->setDisabled(loading);
    libraryFilterLineEditClear->setDisabled(loading);
    //ui->actionSelect_library->setDisabled(loading);
    ui->actionReload_library->setDisabled(loading);
    ui->actionCleanMetadata->setDisabled(loading);
    ui->actionUpdateMetadata->setDisabled(loading);
    ui->actionFix_offset_1024->setDisabled(loading);

    ui->actionThumbnail->setDisabled(loading);
    ui->actionList->setDisabled(loading);
    libraryThumbSizeGroup->setDisabled(loading);
    librarySortGroup->setDisabled(loading);

}
void MainWindow::onLibraryLoadingStatusChange(QString message)
{
    if(!message.isEmpty())
    {
        libraryLoadingInfoLabel->setText(message);
    }
}
void MainWindow::onSetLibraryStopped() {
    LogHandler::Debug("onSetLibraryStopped");
    toggleLibraryLoading(false);
}

void MainWindow::onSetLibraryLoaded()
{
    sortLibraryList(SettingsHandler::getLibrarySortMode());
}

void MainWindow::on_actionSelect_library_triggered()
{
    LibraryManager libraryManager(LibraryType::MAIN, m_xtengine->mediaLibraryHandler(), this);
    libraryManager.exec();
}

void MainWindow::on_LibraryList_itemClicked(QModelIndex index)
{
    // if(index.isValid() && !videoHandler->isPlaying() && !m_xtengine->syncHandler()->isPlayingStandAlone())
    // {
        // LibraryListItem27 selectedFileListItem = index.data().value<LibraryListItem27>();
        // if((videoHandler->isPlaying() && !videoHandler->isPaused()))
        // {
        //     auto playingFile = videoHandler->file();
        //     _playerControlsFrame->setPlayIcon(playingFile == selectedFileListItem.path);
        // }
        // else if(m_xtengine->syncHandler()->isPlayingStandAlone() && !m_xtengine->syncHandler()->isPaused())
        // {
        //     auto playingFile = m_xtengine->syncHandler()->getPlayingStandAloneScript();
        //     _playerControlsFrame->setPlayIcon(playingFile == selectedFileListItem.path);
        // }
        // ui->statusbar->showMessage(selectedFileListItem.nameNoExtension);
    // }
}

void MainWindow::regenerateThumbNail()
{
    if(m_xtengine->mediaLibraryHandler()->thumbProcessRunning()) {
        DialogHandler::MessageBox(this, tr("Thumb process is currently running. Please wait for this process to complete before regenerating."), XLogLevel::Warning);
        return;
    }
    m_xtengine->mediaLibraryHandler()->saveSingleThumb(libraryList->selectedItem().ID);
}

void MainWindow::setThumbNailFromCurrent()
{
    if(m_xtengine->mediaLibraryHandler()->thumbProcessRunning()) {
        DialogHandler::MessageBox(this, tr("Thumb process is currently running. Please wait for this process to complete before regenerating."), XLogLevel::Warning);
        return;
    }
    m_xtengine->mediaLibraryHandler()->saveSingleThumb(libraryList->selectedItem().ID, videoHandler->position());
}

void MainWindow::lockThumb()
{
    LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
    m_xtengine->mediaLibraryHandler()->lockThumb(selectedFileListItem);
}
void MainWindow::unlockThumb()
{
    LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
    m_xtengine->mediaLibraryHandler()->unlockThumb(selectedFileListItem);
}

void MainWindow::on_LibraryList_itemDoubleClicked(QModelIndex index)
{
    auto libraryListItem = libraryList->item(index);
    if(libraryListItem.type == LibraryListItemType::Audio ||
            m_xtengine->mediaLibraryHandler()->isLibraryItemVideo(libraryListItem) ||
            libraryListItem.type == LibraryListItemType::FunscriptType)
    {
        stopAndPlayMedia(libraryListItem);
    }
    else if(libraryListItem.type == LibraryListItemType::PlaylistInternal)
    {
        loadPlaylistIntoLibrary(libraryListItem.nameNoExtension);
    }
}

void MainWindow::playFileFromContextMenu()
{
    if(libraryList->count() > 0)
    {
        LibraryListItem27 libraryListItem = libraryList->selectedItem();
        if(libraryListItem.type == LibraryListItemType::Audio || m_xtengine->mediaLibraryHandler()->isLibraryItemVideo(libraryListItem) || libraryListItem.type == LibraryListItemType::FunscriptType)
        {
            stopAndPlayMedia(libraryListItem);
        }
        else if(libraryListItem.type == LibraryListItemType::PlaylistInternal)
        {
            loadPlaylistIntoLibrary(libraryListItem.nameNoExtension, true);
        }
    }
}

void MainWindow::playFileWithAudioSync()
{

}

void MainWindow::playFileWithCustomScript()
{
    LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
    QFileDialog dialog(FullScreenModalDialog::dialogParent(this));
    dialog.setWindowTitle(tr("Choose script"));
    dialog.setDirectory(QFileInfo(selectedFileListItem.path).absolutePath());
    dialog.setNameFilter(tr("Scripts (*.funscript *.zip)"));
    // Use the Qt (non-native) file dialog so it can be parented on top of the
    // full screen video window; the native OS picker is a separate window we
    // cannot control.
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    FullScreenModalDialog::beginModal(&dialog);
    dialog.exec();
    FullScreenModalDialog::endModal(&dialog);
    QString selectedScript = dialog.selectedFiles().value(0);
    if (selectedScript != Q_NULLPTR)
    {
        stopAndPlayMedia(selectedFileListItem, selectedScript);
    }
}

void MainWindow::playFileWithCustomMedia()
{
    QStringList mediaTypes;
    QStringList videoTypes;
    QStringList audioTypes;
    foreach(auto ext, SettingsHandler::getVideoExtensions())
        videoTypes.append("*."+ext);
    foreach(auto ext, SettingsHandler::getAudioExtensions())
        audioTypes.append("*."+ext);
    mediaTypes.append(videoTypes);
    mediaTypes.append(audioTypes);
    const QString mediaMemeType = "Media (" + mediaTypes.join(QString(" ")) + ")";
    LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
    QFileDialog dialog(FullScreenModalDialog::dialogParent(this));
    dialog.setWindowTitle(tr("Choose media"));
    dialog.setDirectory(QFileInfo(selectedFileListItem.path).absolutePath());
    dialog.setNameFilter(mediaMemeType);
    // Use the Qt (non-native) file dialog so it can be parented on top of the
    // full screen video window; the native OS picker is a separate window we
    // cannot control.
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    FullScreenModalDialog::beginModal(&dialog);
    dialog.exec();
    FullScreenModalDialog::endModal(&dialog);
    QString selectedMedia = dialog.selectedFiles().value(0);
    if (!selectedMedia.isEmpty())
    {
        LibraryListItem27 selectedMediaItem;
        selectedMediaItem.path = selectedMedia;
        auto fileNameTemp = QFileInfo(selectedMedia).fileName();
        QString mediaExtension = "*" + fileNameTemp.remove(0, fileNameTemp.length() - (fileNameTemp.length() - fileNameTemp.lastIndexOf('.')));
        selectedMediaItem.type = videoTypes.contains(mediaExtension) ? LibraryListItemType::Video : LibraryListItemType::Audio;
        selectedMediaItem.script = selectedFileListItem.script;
        selectedMediaItem.zipFile = selectedFileListItem.zipFile;
        stopAndPlayMedia(selectedMediaItem);
    }
}

//Hack because QTAV calls stopped and start out of order
void MainWindow::stopAndPlayMedia(LibraryListItem27 selectedFileListItem, QString customScript)
{
    QFile file(selectedFileListItem.path);
    if (file.exists())
    {
        if ((!videoHandler->isPlaying() && !m_xtengine->syncHandler()->isPlayingStandAlone())
              || ((videoHandler->isPlaying() || videoHandler->isPaused()) && videoHandler->file() != selectedFileListItem.path)
              || (m_xtengine->syncHandler()->isPlayingStandAlone() && m_xtengine->syncHandler()->getPlayingStandAloneScript() != selectedFileListItem.path)
              || !customScript.isEmpty())
        {
            videoHandler->setLoading(true);
            if(videoHandler->isPlaying() || m_xtengine->syncHandler()->isPlayingStandAlone())
            {
                stopMedia();
                if(_waitForStopFuture.isRunning())
                {
                    _waitForStopFuture.cancel();
                    _waitForStopFutureCancel = true;
                    _waitForStopFuture.waitForFinished();
                }

                _waitForStopFuture = QtConcurrent::run([this, selectedFileListItem, customScript]()
                {
                    while(!_mediaStopped)
                    {
                        LogHandler::Info(tr("Waiting for media stop..."));
                        if(!_waitForStopFutureCancel)
                            QThread::msleep(500);
                        else {
                            _waitForStopFutureCancel = false;
                            return;
                        }
                    }
                    emit playVideo(selectedFileListItem, customScript);
                });
            }
            else
            {
                on_playVideo(selectedFileListItem, customScript);
            }
        }
    }

}

void MainWindow::on_playVideo(LibraryListItem27 selectedFileListItem, QString customScript)
{
    QFile file(selectedFileListItem.path);
    if (!file.exists())
    {
        DialogHandler::MessageBox(this, tr("File '") + selectedFileListItem.path + tr("' does not exist!"), XLogLevel::Critical);
        return;
    }

    if ((!videoHandler->isPlaying() && !m_xtengine->syncHandler()->isPlayingStandAlone())
            || (selectedFileListItem.type == LibraryListItemType::FunscriptType && m_xtengine->syncHandler()->getPlayingStandAloneScript() != selectedFileListItem.path)
            || (videoHandler->file() != selectedFileListItem.path
            || !customScript.isEmpty()))
    {
        //QString scriptFile;
        deviceHome();
        videoHandler->setLoading(true);
        m_xtengine->syncHandler()->stopAll();

        //playingLibraryListIndex = libraryList->selectedRow();

        auto item = m_xtengine->mediaLibraryHandler()->findItemByMediaPath(selectedFileListItem.path);
        if(!item)
        {
            DialogHandler::MessageBox(this, tr("Unable to find item in currently selected library"), XLogLevel::Critical);
            return;
        }
        XMediaStateHandler::setPlaying(item);

        if(selectedFileListItem.type != LibraryListItemType::FunscriptType)
        {
            videoHandler->setFile(selectedFileListItem.path);
            _videoPreviewWidget->setFile(selectedFileListItem.path);
            //videoHandler->load();
        }
        //selectedFileListItem.script = customScript.isEmpty() ? selectedFileListItem.zipFile.isEmpty() ? selectedFileListItem.script : selectedFileListItem.zipFile : customScript;
        if(!customScript.isEmpty())
            m_xtengine->syncHandler()->buildScriptItem(selectedFileListItem, customScript);
        SyncLoadState loadState = m_xtengine->syncHandler()->load(selectedFileListItem);
        _playerControlsFrame->setAltScripts(m_xtengine->mediaLibraryHandler()->filterAlternateFunscriptsForMediaItem(item));
        QString filesWithLoadingIssues = "";
        if(selectedFileListItem.type == LibraryListItemType::FunscriptType && m_xtengine->syncHandler()->isLoaded())
            m_xtengine->syncHandler()->playStandAlone();
        else if(selectedFileListItem.type == LibraryListItemType::FunscriptType && !m_xtengine->syncHandler()->isLoaded())
        {
            on_scriptNotFound("No scripts found for the media with the same name: " + selectedFileListItem.path);
            skipForward();
        }
        else if(selectedFileListItem.type != LibraryListItemType::FunscriptType)
            videoHandler->play();

        if(!loadState.invalidScripts.empty())
        {
            filesWithLoadingIssues += "The following scripts had issues loading:\n\n";
            foreach(auto invalidFunscript, loadState.invalidScripts)
                filesWithLoadingIssues += "* " + invalidFunscript + "\n";
            filesWithLoadingIssues += "\n\nThis is may be due to an invalid JSON format.\nTry downloading the script again or asking the script maker.\nYou may also find some information running XTP in debug mode.";
            DialogHandler::MessageBox(this, filesWithLoadingIssues, XLogLevel::Critical);
        }
        if(selectedFileListItem.type != LibraryListItemType::FunscriptType && !m_xtengine->syncHandler()->isLoaded() && !loadState.invalidScripts.contains(selectedFileListItem.script))
        {
            on_scriptNotFound(selectedFileListItem.script);
        }
    }
}

void MainWindow::processMetaData(const LibraryListItem27& libraryListItem)
{
    if(libraryListItem.metadata.lastLoopEnabled && libraryListItem.metadata.lastLoopStart > -1 && libraryListItem.metadata.lastLoopEnd > libraryListItem.metadata.lastLoopStart)
    {
        _playerControlsFrame->SetLoop(true);
    }
}

void MainWindow::updateMetaData(LibraryListItem27* libraryListItem)
{
    if(libraryListItem)
    {
        libraryListItem->metadata.lastPlayPosition = videoHandler->position();
        libraryListItem->metadata.lastLoopEnabled = _playerControlsFrame->getAutoLoop();
        if(libraryListItem->metadata.lastLoopEnabled)
        {
            libraryListItem->metadata.lastLoopStart = _playerControlsFrame->getStartLoop();
            libraryListItem->metadata.lastLoopEnd = _playerControlsFrame->getEndLoop();
        }
        SettingsHandler::updateLibraryListItemMetaData(*libraryListItem);
    }
}

void MainWindow::openEditMetadataDialog(LibraryListItem27 *item)
{
    LibraryItemMetadataDialog::getSettings(libraryList, item, m_xtengine->syncHandler());
}

void MainWindow::on_mainwindow_change(QEvent* event)
{

    if (event->type() == QEvent::WindowStateChange)
    {
        QWindowStateChangeEvent* stateEvent = (QWindowStateChangeEvent*)event;
        if(stateEvent->oldState() == Qt::WindowState::WindowNoState)
        {
            LogHandler::Debug("oldState No state: "+QString::number(stateEvent->oldState()));
        }
        else if(stateEvent->oldState() == Qt::WindowState::WindowMaximized && !videoHandler->isFullScreen() && !_isMaximized)
        {
            LogHandler::Debug("oldState WindowMaximized: "+QString::number(stateEvent->oldState()));
            //QMainWindow::resize(_appSize);
            //QMainWindow::move(_appPos.x() < 10 ? 10 : _appPos.x(), _appPos.y() < 10 ? 10 : _appPos.y());
        }
        else if(stateEvent->oldState() == Qt::WindowState::WindowFullScreen && !_isMaximized)
        {
            LogHandler::Debug("WindowFullScreen to normal: "+QString::number(stateEvent->oldState()));
            QTimer::singleShot(200, [this]{
                QMainWindow::resize(_appSize);
                QMainWindow::move(_appPos.x() < 10 ? 10 : _appPos.x(), _appPos.y() < 10 ? 10 : _appPos.y());
               // videoHandler->resize(_videoSize);
            });
        }
        else if(stateEvent->oldState() == Qt::WindowState::WindowMaximized && !videoHandler->isFullScreen() && !QMainWindow::isMaximized())
        {
            LogHandler::Debug("WindowMaximized to normal");

            _isMaximized = false;
        }
    }
}
//QPoint _mainStackedWidgetPos;
void MainWindow::toggleFullScreen()
{
    // Ignore rapid re-toggles (a double-click's remaining events can be
    // re-delivered to the re-parented view and immediately re-enter fullscreen).
    if(m_fullscreenToggleDebounce.isActive())
        return;
    m_fullscreenToggleDebounce.start();

    if(!videoHandler->isFullScreen())
    {
        QScreen *screen = this->window()->windowHandle()->screen();
        QSize screenSize = screen->size();
        QRect screenLoc = screen->geometry();
        videoHandler->showFullscreen(screenLoc, !libraryWindow->isHidden());
        if(libraryWindow->isHidden())
        {
            setupLibraryGrid(videoHandler->libraryListLayout());
        }
    } else {
        if(libraryWindow->isHidden())
        {
            ui->libraryGrid->addWidget(libraryList, 0, 0, 20, 12);
            ui->libraryFrame->setWindowFlags(Qt::Widget);
            setupLibraryGrid(ui->libraryGrid);
        }
        _controlsHomePlaceHolderGrid->addWidget(_playerControlsFrame);
        videoHandler->showNormal();
    }
//    if(!_isFullScreen)
//    {
//        videoHandler->showFullScreen();
//        LogHandler::Debug("Before full VideoSize: width: "+QString::number(videoHandler->size().width()) + " height: " + QString::number(videoHandler->size().height()));
//        QScreen *screen = this->window()->windowHandle()->screen();
//        QSize screenSize = screen->size();
//        _videoSize = videoHandler->size();
//        _appSize = this->size();
//        _appPos = this->pos();
//        _mainStackedWidgetPos = ui->mainStackedWidget->pos();
//        _isMaximized = this->isMaximized();
//        _isFullScreen = true;
//        //QMainWindow::setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
//        _mediaGrid->removeWidget(videoHandler);
////        _controlsHomePlaceHolderGrid->removeWidget(_playerControlsFrame);

////        placeHolderControlsGrid = new QGridLayout(this);
////        placeHolderControlsGrid->setContentsMargins(0,0,0,0);
////        placeHolderControlsGrid->setSpacing(0);
////        placeHolderControlsGrid->addWidget(_playerControlsFrame);

////        playerControlsPlaceHolder = new QFrame(this);
////        playerControlsPlaceHolder->setLayout(placeHolderControlsGrid);
////        playerControlsPlaceHolder->setContentsMargins(0,0,0,0);
////        playerControlsPlaceHolder->installEventFilter(this);
////        playerControlsPlaceHolder->move(QPoint(0, screenSize.height() - _playerControlsFrame->height()));
////        playerControlsPlaceHolder->setFixedWidth(screenSize.width());
////        playerControlsPlaceHolder->setFixedHeight(_playerControlsFrame->height());
////        playerControlsPlaceHolder->setFocusPolicy(Qt::StrongFocus);
//        int rows = screenSize.height() / _playerControlsFrame->height();
//        ui->fullScreenGrid->addWidget(videoHandler, 0, 0, rows, 5);
////        ui->fullScreenGrid->addWidget(playerControlsPlaceHolder, rows - 1, 0, 1, 5);

////        if(libraryWindow == nullptr || libraryWindow->isHidden())
////        {
////            libraryOverlay = true;
////            placeHolderLibraryGrid = new QGridLayout(this);
////            placeHolderLibraryGrid->setContentsMargins(0,0,0,0);
////            placeHolderLibraryGrid->setSpacing(0);
////            placeHolderLibraryGrid->addWidget(libraryList);

////            playerLibraryPlaceHolder = new QFrame(this);
////            playerLibraryPlaceHolder->setLayout(placeHolderLibraryGrid);
////            playerLibraryPlaceHolder->setContentsMargins(0,0,0,0);
////            playerLibraryPlaceHolder->installEventFilter(this);
////            playerLibraryPlaceHolder->move(QPoint(0, screenSize.height()));
////            playerLibraryPlaceHolder->setFixedWidth(ui->libraryFrame->width());
////            playerLibraryPlaceHolder->setFixedHeight(screenSize.height() - _playerControlsFrame->height());
////            ui->fullScreenGrid->addWidget(playerLibraryPlaceHolder, 0, 0, rows - 1, 2);
////            libraryList->setProperty("cssClass", "fullScreenLibrary");
////            _playerControlsFrame->style()->unpolish(libraryList);
////            _playerControlsFrame->style()->polish(libraryList);
////            hideLibrary();
////        }

////        _playerControlsFrame->setProperty("cssClass", "fullScreenControls");
////        _playerControlsFrame->style()->unpolish(_playerControlsFrame);
////        _playerControlsFrame->style()->polish(_playerControlsFrame);
//        ui->mainStackedWidget->setCurrentIndex(1);
//        QMainWindow::centralWidget()->layout()->setMargin(0);
//        QMainWindow::showFullScreen();
//        LogHandler::Debug("After full VideoSize: width: "+QString::number(videoHandler->size().width()) + " height: " + QString::number(videoHandler->size().height()));
//        videoHandler->layout()->setMargin(0);
//        ////ui->mainStackedWidget->move(QPoint(0, 0));
//        //hideControls();
//        ui->menubar->hide();
//        ui->statusbar->hide();
//        QMainWindow::setFocus();
//    }
//    else
//    {
//        ui->mainStackedWidget->setCurrentIndex(0);
//        LogHandler::Debug("Before Normal VideoSize: width: "+QString::number(videoHandler->size().width()) + " height: " + QString::number(videoHandler->size().height()));
//        ui->fullScreenGrid->removeWidget(videoHandler);
//        _mediaGrid->addWidget(videoHandler, 0, 0, 3, 5);
////        playerControlsPlaceHolder->layout()->removeWidget(_playerControlsFrame);
////        ui->fullScreenGrid->removeWidget(playerControlsPlaceHolder);
////        _playerControlsFrame->setWindowFlags(Qt::Widget);
////        _controlsHomePlaceHolderGrid->addWidget(_playerControlsFrame);
////        _playerControlsFrame->setProperty("cssClass", "windowedControls");
////        _playerControlsFrame->style()->unpolish(_playerControlsFrame);
////        _playerControlsFrame->style()->polish(_playerControlsFrame);
////        libraryList->setProperty("cssClass", "windowedLibrary");
////        libraryList->style()->unpolish(libraryList);
////        libraryList->style()->polish(libraryList);

////        if(libraryOverlay)
////        {
////            placeHolderLibraryGrid->removeWidget(libraryList);
////            ui->fullScreenGrid->removeWidget(playerLibraryPlaceHolder);
////            libraryList->setMinimumSize(QSize(0, 0));
////            libraryList->setMaximumSize(QSize(16777215, 16777215));
////            ui->libraryGrid->addWidget(libraryList, 0, 0, 20, 12);
////            windowedLibraryButton->raise();
////            randomizeLibraryButton->raise();
////            libraryOverlay = false;
////            delete placeHolderLibraryGrid;
////            delete playerLibraryPlaceHolder;
////        }

//        videoHandler->layout()->setMargin(9);
//        QMainWindow::centralWidget()->layout()->setMargin(9);


//        if(_isMaximized)
//        {
//            QMainWindow::showMaximized();
//        }
//        else
//        {
//            QMainWindow::showNormal();
//        }
//        LogHandler::Debug("After Normal VideoSize: width: "+QString::number(videoHandler->size().width()) + " height: " + QString::number(videoHandler->size().height()));
//        ui->menubar->show();
//        ui->statusbar->show();
//        //_playerControlsFrame->show();
//        //libraryList->show();
//        _isFullScreen = false;
//        //QMainWindow::setWindowFlags(Qt::WindowFlags());
////        delete placeHolderControlsGrid;
////        delete playerControlsPlaceHolder;
//    }
}


void MainWindow::on_VolumeSlider_valueChanged(int value)
{
    videoHandler->setVolume(value);
    SettingsHandler::setPlayerVolume(value);
}

void MainWindow::on_PlayBtn_clicked()
{
    if (libraryList->count() > 0)
    {
        LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
        if(videoHandler->isPaused() || videoHandler->isPlaying())
        {
            videoHandler->togglePause();
            // m_xtengine->syncHandler()->setPause(videoHandler->isPaused());
        }
        else if(m_xtengine->syncHandler()->isPlayingStandAlone())
        {
            m_xtengine->syncHandler()->togglePause();
        }
        else if(!selectedFileListItem.nameNoExtension.isEmpty() && selectedFileListItem.type == LibraryListItemType::PlaylistInternal)
        {
            loadPlaylistIntoLibrary(selectedFileListItem.nameNoExtension, true);
        }
        else if(!selectedFileListItem.ID.isEmpty())
        {
            stopAndPlayMedia(selectedFileListItem);
        }
    }
}

LibraryListItem27 MainWindow::setCurrentLibraryRow(int row)
{
    if(libraryList->count() > 0)
    {
        libraryList->setCurrentRow(row);
        auto item = libraryList->item(row);
        on_LibraryList_itemClicked(libraryList->itemIndex(row));
        return item;
    }
    return LibraryListItem27();
}

void MainWindow::on_togglePaused(bool paused)
{
    _playerControlsFrame->togglePause(paused);
    if(paused)
        deviceSwitchedHome();
}

void MainWindow::stopMedia()
{
    if(videoHandler->isPlaying())
    {
        videoHandler->stop();
    }
    if(m_xtengine->syncHandler()->isPlayingStandAlone())
    {
        m_xtengine->syncHandler()->stopStandAloneFunscript();
    }
}

void MainWindow::on_MuteBtn_toggled(bool checked)
{
    videoHandler->toggleMute();
}

void MainWindow::on_fullScreenBtn_clicked()
{
    toggleFullScreen();
}

void MainWindow::on_seekslider_hover(QPoint position, qint64 sliderValue)
{
    auto item = XMediaStateHandler::getPlaying();
    auto closeTimelinePreview = _videoPreviewWidget && _videoPreviewWidget->isVisible() && _playerControlsFrame->getTimeLineMousePressed();
    if(item && (item->type == LibraryListItemType::Video || item->type == LibraryListItemType::VR)
            && !m_xtengine->syncHandler()->isPlayingStandAlone() &&
            !_playerControlsFrame->getTimeLineMousePressed() &&
            (videoHandler->isPlaying() || videoHandler->isPaused()))
    {
        if(XTPSettings::getDisableTimeLinePreview())
        {
            QToolTip::showText(QCursor::pos(), QTime(0, 0, 0).addMSecs(sliderValue).toString(QString::fromLatin1("HH:mm:ss")));
            if(closeTimelinePreview)
            {
                _videoPreviewWidget->close();
            }
        }
        else
        {
            QPoint gpos = QPoint(0, _playerControlsFrame->getTimeSliderGlobalPosition().y()) + QPoint(QCursor::pos().x(),0);
            _videoPreviewWidget->preview(gpos, sliderValue);
        }
    }
    else if(closeTimelinePreview)
    {
        _videoPreviewWidget->close();
    }
}

void MainWindow::on_seekslider_leave()
{
    if (!_videoPreviewWidget || !_videoPreviewWidget->isVisible())
    {
        return;
    }
    _videoPreviewWidget->close();
//    delete videoPreviewWidget;
//    videoPreviewWidget = NULL;
}

void MainWindow::on_timeline_currentTimeMove(qint64 position)
{
    //position = mediaPosition();
    LogHandler::Debug("position: "+ QString::number(position));
    bool isStandAloneFunscriptPlaying = m_xtengine->syncHandler()->isPlayingStandAlone();
    //qint64 duration = isStandAloneFunscriptPlaying ? m_xtengine->syncHandler()->getFunscriptMax() : videoHandler->duration();

    LogHandler::Debug("playerPosition: "+ QString::number(position));
    if(position <= 0)
        position = 50;
    isStandAloneFunscriptPlaying ? m_xtengine->syncHandler()->setFunscriptTime(position) : videoHandler->setPosition(position);
}


void MainWindow::onLoopRange_valueChanged(qint64 currentTime, qint64 startLoop, qint64 endLoop)
{
    bool isStandAloneFunscriptPlaying = m_xtengine->syncHandler()->isPlayingStandAlone();
    //qint64 duration = isStandAloneFunscriptPlaying ? m_xtengine->syncHandler()->getFunscriptMax() : videoHandler->duration();
    qint64 position = mediaPosition();

    //qint64 currentVideoPositionPercentage = XMath::mapRange(mediaPosition,  (qint64)0, duration, (qint64)0, (qint64)100);
    //qint64 destinationVideoPosition = XMath::mapRange((qint64)position, (qint64)0, (qint64)100,  (qint64)0, duration);

    //_playerControlsFrame->setSeekSliderToolTip(currentTime);

    if(endLoop > 0) {
        if(position < startLoop || position >= endLoop)
        {
            isStandAloneFunscriptPlaying ? m_xtengine->syncHandler()->setFunscriptTime(startLoop) : videoHandler->setPosition(startLoop);
        }
    }
//    else if (mediaPosition >= endLoop)
//    {
//        //qint64 startLoopVideoPosition = XMath::mapRange((qint64)startLoop, (qint64)0, (qint64)100,  (qint64)0, duration);
//        if(startLoop <= 0)
//            startLoop = 50;
//        if (mediaPosition != startLoop)
//            isStandAloneFunscriptPlaying ? m_xtengine->syncHandler()->setFunscriptTime(startLoop) : videoHandler->setPosition(startLoop);
//    }
}

void MainWindow::on_media_positionChanged(qint64 positionIgnored)
{
    bool isStandAloneFunscriptPlaying = m_xtengine->syncHandler()->isPlayingStandAlone();
    qint64 duration = mediaDuration();
    qint64 position = mediaPosition();
   // qint64 videoToSliderPosition = XMath::mapRange(position,  (qint64)0, duration, (qint64)0, (qint64)100);
//    if (!_playerControlsFrame->getAutoLoop())
//    {
//        if (duration > 0)
//        {
//            _playerControlsFrame->setTime(position);
//        }
//    }
    if(_playerControlsFrame->getAutoLoop())
    {
        qint64 endLoopToVideoPosition = _playerControlsFrame->getEndLoop();
        //qint64 endLoopToVideoPosition = XMath::mapRange((qint64)endLoop, (qint64)0, (qint64)100,  (qint64)0, duration);
        if (position >= endLoopToVideoPosition || (endLoopToVideoPosition == duration && position >= duration - 2000))
        {
            qint64 startLoopVideoPosition = _playerControlsFrame->getStartLoop();
            //qint64 startLoopVideoPosition = XMath::mapRange((qint64)startLoop, (qint64)0, (qint64)100,  (qint64)0, duration);
            if (position != startLoopVideoPosition)
                isStandAloneFunscriptPlaying ? m_xtengine->syncHandler()->setFunscriptTime(startLoopVideoPosition) : videoHandler->seek(startLoopVideoPosition);

//TODO create a marker that doesnt intrude on the viewer experience.
//        QPoint gpos;
//        qint64 videoToSliderPosition = XMath::mapRange(position,  (qint64)0, duration, (qint64)0, (qint64)100);
//        int hoverposition = XMath::mapRange((int)videoToSliderPosition,  (int)0, (int)100, (int)0, _playerControlsFrame->getSeekSliderWidth()) - 15;
//        if(_isFullScreen)
//        {
//            gpos = mapToGlobal(playerControlsPlaceHolder->pos() + _playerControlsFrame->getTimeSliderPosition() + QPoint(hoverposition, 0));
//            QToolTip::showText(gpos, QTime(0, 0, 0).addMSecs(position).toString(QString::fromLatin1("HH:mm:ss")), this);
//        }
//        else
//        {
//            auto tootipPos = mapToGlobal(QPoint(ui->medialAndControlsFrame->pos().x(), 0) + _controlsHomePlaceHolderFrame->pos() + _playerControlsFrame->getTimeSliderPosition() + QPoint(hoverposition, 0));
//            QToolTip::showText(tootipPos, QTime(0, 0, 0).addMSecs(position).toString(QString::fromLatin1("HH:mm:ss")), this);
//            gpos = QPoint(ui->medialAndControlsFrame->pos().x(), 0) + _controlsHomePlaceHolderFrame->pos() + _playerControlsFrame->getTimeSliderPosition() + QPoint(hoverposition, 0);
//        }
        }
    }
    // LogHandler::Debug("Media position: "+ QString::number(position));
    _playerControlsFrame->updateTimeDurationLabels(position, duration);
    _playerControlsFrame->setTime(position);
    //    QString timeCurrent = QTime(0, 0, 0).addMSecs(position).toString(QString::fromLatin1("HH:mm:ss"));
    //    QString timeDuration = QTime(0, 0, 0).addMSecs(duration).toString(QString::fromLatin1("HH:mm:ss"));
    //    QString timeStamp = timeCurrent.append("/").append(timeDuration);
    //    ui->lblCurrentDuration->setText(timeStamp);
}


void MainWindow::on_standaloneFunscript_start()
{
    LogHandler::Debug("Enter on_standaloneFunscript_start");
//    if(m_xtengine->connectionHandler()->getSelectedInputDevice())
//        m_xtengine->connectionHandler()->getSelectedInputDevice()->dispose();
    videoHandler->setLoading(false);
    _playerControlsFrame->resetMediaControlStatus(true);
}

void MainWindow::on_standaloneFunscript_stop()
{
    LogHandler::Debug("Enter on_standaloneFunscript_stop");
    auto item = XMediaStateHandler::getPlaying();
    if(item)
        updateMetaData(item);
    videoHandler->setLoading(false);
    _playerControlsFrame->resetMediaControlStatus(false);
    XMediaStateHandler::stop();
}

void MainWindow::on_media_start()
{
    LogHandler::Debug("Enter on_media_start");
    if(m_xtengine->connectionHandler()->getSelectedInputConnection())
        m_xtengine->connectionHandler()->getSelectedInputConnection()->dispose();
    m_xtengine->syncHandler()->on_other_media_state_change(XMediaState::Playing);
    if (m_xtengine->syncHandler()->isLoaded())
    {
        m_xtengine->syncHandler()->syncOtherMediaFunscript([this] () -> InputConnectionPacket {
            return {
                videoHandler->file(), // QString path;
                videoHandler->duration(), // qint64 duration;
                videoHandler->position(), // qint64 currentTime;
                videoHandler->getSpeed(),// double playbackSpeed;
                !videoHandler->isPaused(),// bool playing;
                !videoHandler->isPlaying()// bool stopped;
            };
        });
    }
    videoHandler->setLoading(false);
    _playerControlsFrame->resetMediaControlStatus(true);
    _mediaStopped = false;
}

void MainWindow::on_media_stop()
{
    LogHandler::Debug("Enter on_media_stop");
    auto item = XMediaStateHandler::getPlaying();
    if(item)
        updateMetaData(item);
    m_xtengine->syncHandler()->on_other_media_state_change(XMediaState::Stopped);
    videoHandler->setLoading(false);
    _playerControlsFrame->resetMediaControlStatus(false);
    m_xtengine->syncHandler()->stopOtherMediaFunscript();
    XMediaStateHandler::stop();
    videoHandler->setSpeed(1.0);

    _videoPreviewWidget->stop();
    _mediaStopped = true;
}

void MainWindow::on_scriptNotFound(QString message)
{
    m_xtengine->syncHandler()->reset();
    if(!SettingsHandler::getDisableNoScriptFound())
        NoMatchingScriptDialog::show(this, message);
}

//void MainWindow::on_noScriptsFound(QString message)
//{
//    m_xtengine->syncHandler()->reset();
//    if(!SettingsHandler::getDisableNoScriptFound())
//        DialogHandler::MessageBox(this, message, XLogLevel::Critical);
//}

void MainWindow::onFunscriptSearchResult(QString mediaPath, QString funscriptPath, qint64 mediaDuration)
{
//    if(m_xtengine->syncHandler()->isPlaying())
//        return;

    if (!funscriptFileSelectorOpen && m_xtengine->connectionHandler()->isOutputConnected())
    {
        bool saveLinkedScript = false;

        //If the above locations fail ask the user to select a file manually.
        if (funscriptPath.isEmpty())
        {
            if(!SettingsHandler::getDisableVRScriptSelect())
            {
                LogHandler::Debug("onFunscriptSearchResult Enter no scripts found. Ask user");
                onText_to_speech("Script for video playing in VR not found. Please check your computer to select a script.");
                funscriptFileSelectorOpen = true;
                // TODO: Caused crash on debian 13 wayland 2/12/26.
                funscriptPath = QFileDialog::getOpenFileName(this, "Choose script for video: " + mediaPath, SettingsHandler::mediaLibrarySettings->getLast(LibraryType::MAIN), "Script Files (*.funscript);;Zip (*.zip)");
                funscriptFileSelectorOpen = false;
                saveLinkedScript = true;
                //LogHandler::Debug("funscriptPath: "+funscriptPath);
                if(funscriptPath.isEmpty())
                {
                    LogHandler::Debug("Funscript selector canceled");
                    vrScriptSelectorCanceled = true;
                }
            }
        }

        if(!funscriptPath.isEmpty())
        {
//            LogHandler::Debug("Starting sync: "+funscriptPath);
//            auto fileName = QUrl(mediaPath).fileName();
//            auto itemRef = m_xtengine->mediaLibraryHandler()->findItemByName(QUrl(mediaPath).fileName());
//            if(!itemRef) {
//                LogHandler::Error("NO vr item found in media library");
//                processVRMetaData(mediaPath, funscriptPath, mediaDuration);
//            } else {
//                XMediaStateHandler::setPlaying(itemRef);
//            }
//            m_xtengine->syncHandler()->syncInputDeviceFunscript(funscriptPath);
            if(saveLinkedScript)
            {
                LogHandler::Debug("Saving script into data: "+funscriptPath);
                //Store the location of the file so the user doesnt have to select it again.
                SettingsHandler::setLinkedVRFunscript(mediaPath, funscriptPath);
                SettingsHandler::SaveLinkedFunscripts();
            }
        }
    }
}

///
/// \brief MainWindow::on_sendTCode This sends tcode when a method
/// other than funscript is executed.
/// \param value
///
void MainWindow::on_sendTCode(QString value)
{
    if(m_xtengine->connectionHandler()->isOutputConnected())
    {
        if(SettingsHandler::getFunscriptLoaded( TCodeChannelLookup::Stroke()) &&
                m_xtengine->syncHandler()->isPlaying() &&
                ((videoHandler->isPlaying() && !videoHandler->isPaused())
                    || (m_xtengine->connectionHandler()->getSelectedInputConnection() && m_xtengine->connectionHandler()->getSelectedInputConnection()->isPlaying())))
        {
            // Remove stroke channel when theres a stroke funscript playing
            static const QRegularExpression rx("L0[^\\s]*\\s?");
            value = value.remove(rx);
        }

        if((value.contains(TCodeChannelLookup::Suck()) && value.contains(TCodeChannelLookup::SuckPosition())))
        {
            static const QRegularExpression rx("A1[^\\s]*\\s?");
            value = value.remove(rx);
        }
        m_xtengine->connectionHandler()->sendTCode(value);
    }
}

void MainWindow::on_skipForwardButton_clicked()
{
    skipForward();
}

void MainWindow::on_skipBackButton_clicked()
{
    skipBack();
}

void MainWindow::on_media_statusChanged(XMediaStatus status)
{
    switch (status) {
    case XMediaStatus::EndOfMedia:
        if (!_playerControlsFrame->getAutoLoop())
            skipForward();
    break;
    case XMediaStatus::NoMedia:
        //status = tr("No media");
        break;
    case XMediaStatus::InvalidMedia:
        //status = tr("Invalid meida");
        break;
    case XMediaStatus::BufferingMedia:
        videoHandler->setLoading(true);
        break;
    case XMediaStatus::BufferedMedia:
        videoHandler->setLoading(false);
        break;
    case XMediaStatus::LoadingMedia:
        videoHandler->setLoading(true);
        break;
    case XMediaStatus::LoadedMedia:
        videoHandler->setLoading(false);
        _playerControlsFrame->setSubtitles(videoHandler->getSubtitleTracks());
        break;
    case XMediaStatus::StalledMedia:

        break;
    default:
        //status = QString();
        //onStopPlay();
        break;
    }
}

void MainWindow::skipForward(uint8_t iterationCount)
{
    if (libraryList->count() > 0)
    {
        LibraryListItem27 libraryListItem;
        int index = libraryList->selectedRow() + 1;
        if(index < libraryList->count())
        {
            libraryListItem = setCurrentLibraryRow(index);
        }
        else
        {
            libraryListItem = setCurrentLibraryRow(0);
            iterationCount++;
        }

        if(libraryListItem.type == LibraryListItemType::PlaylistInternal || (SettingsHandler::getSkipPlayingStandAloneFunscriptsInLibrary() && libraryListItem.type == LibraryListItemType::FunscriptType))
        {
            if(iterationCount < 2)
                skipForward(iterationCount);// Avoid infinit loop when only funscripts or playlists are shown
        }
        else
            stopAndPlayMedia(libraryListItem);
    }
}

void MainWindow::skipBack()
{
    if (libraryList->count() > 0)
    {
        if(!videoHandler->isPlaying() || videoHandler->position() < 5000)
        {
            LibraryListItem27 libraryListItem;
            int index = libraryList->selectedRow() - 1;
            if(index >= 0)
            {
                libraryListItem = setCurrentLibraryRow(index);
            }
            else
            {
                libraryListItem = setCurrentLibraryRow(libraryList->count() - 1);
            }

            if(libraryListItem.type == LibraryListItemType::PlaylistInternal)
            {
                skipBack();
            }
            else
                stopAndPlayMedia(libraryListItem);
        }
        else
            videoHandler->seek(50);
    }
}

void MainWindow::rewind()
{
    qint64 position = videoHandler->position();
    qint64 videoIncrement = SettingsHandler::getVideoIncrement() * 1000;
    if (position > videoIncrement)
        if(m_xtengine->syncHandler()->isPlayingStandAlone())
            m_xtengine->syncHandler()->setFunscriptTime(m_xtengine->syncHandler()->getFunscriptTime() - videoIncrement);
        else
            videoHandler->seek(videoHandler->position() - videoIncrement);
    else
        skipBack();
}

void MainWindow::fastForward()
{
    qint64 position = videoHandler->position();
    qint64 videoIncrement = SettingsHandler::getVideoIncrement() * 1000;
    if (position < videoHandler->duration() - videoIncrement)
        if(m_xtengine->syncHandler()->isPlayingStandAlone())
            m_xtengine->syncHandler()->setFunscriptTime(m_xtengine->syncHandler()->getFunscriptTime() + videoIncrement);
        else
            videoHandler->seek(videoHandler->position() + videoIncrement);
    else
        skipForward();
}

void MainWindow::media_double_click_event(QMouseEvent * event)
{
    if (event->button() == Qt::LeftButton )
    {
        MainWindow::toggleFullScreen();
    }
}
void MainWindow::media_single_click_event(QMouseEvent * event)
{
    if (event->button() == Qt::MouseButton::RightButton)
    {
        videoHandler->togglePause();
    }
}

void MainWindow::on_output_device_connectionChanged(ConnectionChangedSignal event)
{
    auto selectedOutputDevice = m_xtengine->connectionHandler()->getSelectedOutputConnection();
    if(event.type == ConnectionDirection::Output && (!selectedOutputDevice || selectedOutputDevice->name() == event.connectionName))
    {
        deviceConnected = event.status == ConnectionStatus::Connected;
        if(deviceConnected)
        {
            connectionStatusLabel->setProperty("cssClass", "connectionStatusConnected");
        }
        else if(event.status == ConnectionStatus::Connecting)
            connectionStatusLabel->setProperty("cssClass", "connectionStatusConnecting");
        QString message = "";
        if (event.connectionName == ConnectionInterface::Serial)
        {
            message += "Serial: ";
        }
        else if(event.connectionName == ConnectionInterface::Network)
        {
            message += "Network: ";
        }
        message += " " + event.message;
        connectionStatusLabel->setText(message);
        if(event.status == ConnectionStatus::Error || event.status == ConnectionStatus::Disconnected)
        {
            retryConnectionButton->show();
            connectionStatusLabel->setProperty("cssClass", "connectionStatusDisconnected");
        }
        else
        {
            retryConnectionButton->hide();
        }
        connectionStatusLabel->style()->unpolish(connectionStatusLabel);
        connectionStatusLabel->style()->polish(connectionStatusLabel);
    }
}

void MainWindow::on_gamepad_connectionChanged(ConnectionChangedSignal event)
{
    QString message = "";
    message += "Gamepad: ";
    message += " " + event.message;
    QPixmap bgPixmap;
    if(event.status == ConnectionStatus::Connected)
    {
        bgPixmap.load(("://images/gamepad-icon.png"));
    }
    else if(event.status == ConnectionStatus::Disconnected)
    {

        bgPixmap.load(("://images/gamepad-icon-disconnected.png"));
    }
    else if(event.status == ConnectionStatus::Connecting)
    {
        bgPixmap.load(("://images/gamepad-icon-disconnected.png"));
    }
    QPixmap scaled = bgPixmap.scaled({40, 30}, Qt::AspectRatioMode::KeepAspectRatio);
    gamepadConnectionStatusLabel->setPixmap(scaled);
    gamepadConnectionStatusLabel->setToolTip(message);
}


void MainWindow::on_input_device_connectionChanged(ConnectionChangedSignal event)
{
    auto selectedInputDevice = m_xtengine->connectionHandler()->getSelectedInputConnection();
    if(event.type == ConnectionDirection::Input && (!selectedInputDevice || selectedInputDevice->name() == event.connectionName))
    {
        QString message = "";
        if(event.connectionName == ConnectionInterface::None) {
            ui->actionChange_current_deo_script->setEnabled(false);
            vrConnectionStatusLabel->hide();
            vrRetryConnectionButton->hide();
        }
        else if(event.connectionName == ConnectionInterface::XTPWeb)
            message += tr("XTP Web: ");
        else
            message += event.connectionName == ConnectionInterface::Whirligig ? tr("Whirligig: ") : tr("HereSphere: ");
        message += " " + event.message;
        vrConnectionStatusLabel->setText(message);

        if(event.status == ConnectionStatus::Error) {
            DialogHandler::MessageBox(this, tr("Input connection error: ")+event.message, XLogLevel::Critical);
        }
        else if(event.status == ConnectionStatus::Connected)
        {
            ui->actionChange_current_deo_script->setEnabled(event.connectionName != ConnectionInterface::XTPWeb);
            vrRetryConnectionButton->hide();
            stopMedia();

        }
        else if(event.status == ConnectionStatus::Connecting)
        {
            vrConnectionStatusLabel->show();
        }
        else
        {
            ui->actionChange_current_deo_script->setEnabled(false);
            vrConnectionStatusLabel->hide();
            vrRetryConnectionButton->hide();
        }
    }
}

void MainWindow::on_actionAbout_triggered()
{
    DialogHandler::ShowAboutDialog(this, XTPSettings::XTPVersionTimeStamp, SettingsHandler::XTEVersionTimeStamp, TCodeChannelLookup::getSelectedTCodeVersionName(),
                                   XTPSettings::XTPCommit + " (" + XTPSettings::XTPCommitDate + ")",
                                   SettingsHandler::XTECommit + " (" + SettingsHandler::XTECommitDate + ")");
}

void MainWindow::on_actionDonate_triggered()
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1("https://www.patreon.com/Khrull")));
}

void MainWindow::on_actionSettings_triggered()
{
    _xSettings->initLive();
    _xSettings->show();
}

void MainWindow::on_actionThumbnail_triggered()
{
    SettingsHandler::setLibraryView(LibraryView::Thumb);
    changeLibraryDisplayMode(LibraryView::Thumb);
}

void MainWindow::on_actionList_triggered()
{
    SettingsHandler::setLibraryView(LibraryView::List);
    changeLibraryDisplayMode(LibraryView::List);
}

void MainWindow::changeLibraryDisplayMode(LibraryView value)
{
    LibraryView converted = LibraryView::Thumb;
    if(libraryList->viewMode() == QListView::ViewMode::ListMode) {
        converted = LibraryView::List;
    }

    if(converted != value)
    {
        switch(value)
        {
            case LibraryView::List:
                libraryList->setResizeMode(QListView::Fixed);
                libraryList->setFlow(QListView::TopToBottom);
                libraryList->setViewMode(QListView::ListMode);
                libraryList->setSpacing(0);
            break;
            case LibraryView::Thumb:
                libraryList->setResizeMode(QListView::Adjust);
                libraryList->setFlow(QListView::LeftToRight);
                libraryList->setViewMode(QListView::IconMode);
                libraryList->setSpacing(2);
            break;
        }

        libraryList->updateGeometries();
        _librarySortFilterProxyModel->setLibraryViewMode(value);
        _playListViewModel->setLibraryViewMode(value);
        setThumbSize(SettingsHandler::getThumbSize());
    }
//    if(selectedPlaylistItems.length() > 0)
//    {
//        libraryList->setDragEnabled(true);
//        libraryList->setDragDropMode(QAbstractItemView::DragDrop);
//        libraryList->setDefaultDropAction(Qt::MoveAction);
//        libraryList->setMovement(QListView::Movement::Snap);
//    }
}

void MainWindow::updateThumbSizeUI(int size)
{
    switch(size)
    {
        case 75:
            action75_Size->setChecked(true);
        break;
        case 100:
            action100_Size->setChecked(true);
        break;
        case 125:
            action125_Size->setChecked(true);
        break;
        case 150:
            action150_Size->setChecked(true);
        break;
        case 175:
            action175_Size->setChecked(true);
        break;
        case 200:
            action200_Size->setChecked(true);
        break;
        default:
            actionCustom_Size->setChecked(true);
        break;
    }
}

void MainWindow::on_action75_triggered()
{
    SettingsHandler::setThumbSize(75);
    setThumbSize(75);
}

void MainWindow::on_action100_triggered()
{
    SettingsHandler::setThumbSize(100);
    setThumbSize(100);
}

void MainWindow::on_action125_triggered()
{
    SettingsHandler::setThumbSize(125);
    setThumbSize(125);
}

void MainWindow::on_action150_triggered()
{
    SettingsHandler::setThumbSize(150);
    setThumbSize(150);
}

void MainWindow::on_action175_triggered()
{
    SettingsHandler::setThumbSize(175);
    setThumbSize(175);
}

void MainWindow::on_action200_triggered()
{
    SettingsHandler::setThumbSize(200);
    setThumbSize(200);
}

void MainWindow::on_actionCustom_triggered()
{
    bool ok;
    int size = QInputDialog::getInt(this, tr("Custom size"), "Size (Max:"+QString::number(SettingsHandler::getMaxThumbnailSize().height()) + ")",
                                         SettingsHandler::getThumbSize(), 1, SettingsHandler::getMaxThumbnailSize().height(), 50, &ok);
    if (ok && size > 0)
    {
        SettingsHandler::setThumbSize(size);
        setThumbSize(size);
    }
}

void MainWindow::setThumbSize(int size)
{
    //resizeThumbs(size);
    ImageFactory::clearCache();
    videoHandler->setMinimumHeight(size);
    videoHandler->setMinimumWidth(size);


//    if(SettingsHandler::getLibraryView() == LibraryView::List)
//        libraryList->setViewMode(QListView::ListMode);
//    else
//        libraryList->setViewMode(QListView::IconMode);

}
bool MainWindow::isLibraryLoading()
{
    return m_xtengine->mediaLibraryHandler()->isLibraryProcessing() || loadingLibraryFuture.isRunning();
}

void MainWindow::resizeThumbs(int size)
{
//    if(!isLibraryLoading())
//    {
//        toggleLibraryLoading(true);
//        onLibraryLoadingStatusChange("Resizing thumbs...");
//        loadingLibraryFuture = QtConcurrent::run([this, size]() {
//            QSize newSize = {size, size};
//            for(int i = 0; i < libraryList->count(); i++)
//            {
//                if(loadingLibraryStop)
//                    return;
//                ((LibraryListWidgetItem*)libraryList->item(i))->updateThumbSize(newSize);
//            }
//            emit libraryIconResized(newSize);
//        });
//    }
}

//void MainWindow::libraryListSetIconSize(QSize newSize)
//{
//    libraryList->setIconSize(newSize);
//    toggleLibraryLoading(false);
//}

void MainWindow::updateLibrarySortUI(LibrarySortMode mode)
{
    switch(mode)
    {
        case LibrarySortMode::NAME_ASC:
            actionNameAsc_Sort->setChecked(true);
        break;
        case LibrarySortMode::NAME_DESC:
            actionNameDesc_Sort->setChecked(true);
        break;
        case LibrarySortMode::CREATED_ASC:
            actionCreatedAsc_Sort->setChecked(true);
        break;
        case LibrarySortMode::CREATED_DESC:
            actionCreatedDesc_Sort->setChecked(true);
        break;
        case LibrarySortMode::ADDED_ASC:
            actionAddedAsc_Sort->setChecked(true);
            break;
        case LibrarySortMode::ADDED_DESC:
            actionAddedDesc_Sort->setChecked(true);
            break;
        case LibrarySortMode::RANDOM:
            actionRandom_Sort->setChecked(true);
        break;
        case LibrarySortMode::TYPE_ASC:
            actionTypeAsc_Sort->setChecked(true);
        break;
        case LibrarySortMode::TYPE_DESC:
            actionTypeDesc_Sort->setChecked(true);
        break;
    }
}

void MainWindow::on_actionNameAsc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::NAME_ASC);
    sortLibraryList(LibrarySortMode::NAME_ASC);
}
void MainWindow::on_actionNameDesc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::NAME_DESC);
    sortLibraryList(LibrarySortMode::NAME_DESC);
}
void MainWindow::on_actionRandom_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::RANDOM);
    sortLibraryList(LibrarySortMode::RANDOM);
}
void MainWindow::on_actionCreatedAsc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::CREATED_ASC);
    sortLibraryList(LibrarySortMode::CREATED_ASC);
}
void MainWindow::on_actionCreatedDesc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::CREATED_DESC);
    sortLibraryList(LibrarySortMode::CREATED_DESC);
}
void MainWindow::on_actionAddedAsc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::ADDED_ASC);
    sortLibraryList(LibrarySortMode::ADDED_ASC);
}
void MainWindow::on_actionAddedDesc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::ADDED_DESC);
    sortLibraryList(LibrarySortMode::ADDED_DESC);
}
void MainWindow::on_actionTypeAsc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::TYPE_ASC);
    sortLibraryList(LibrarySortMode::TYPE_ASC);
}
void MainWindow::on_actionTypeDesc_triggered()
{
    SettingsHandler::setLibrarySortMode(LibrarySortMode::TYPE_DESC);
    sortLibraryList(LibrarySortMode::TYPE_DESC);
}

void MainWindow::sortLibraryList(LibrarySortMode sortMode)
{
    if(sortMode == LibrarySortMode::RANDOM)
    {
//        if(!isLibraryLoading())
//        {
//            toggleLibraryLoading(true);
//            onLibraryLoadingStatusChange("Randomizing...");
//            //libraryList->clear();

//            loadingLibraryFuture = QtConcurrent::run([this]() {
//                //Fisher and Yates algorithm
//                auto cachedItems = m_xtengine->mediaLibraryHandler()->getLibraryCache();
//                int n = cachedItems.count() - 1;

//                QList<LibraryListItem27> randomized;
//                int index_arr[n];
//                int index;

//                for (int i = 0; i < n; i++)
//                {
//                    if(loadingLibraryStop)
//                        return;
//                    index_arr[i] = 0;
//                }

//                for (int i = 0; i < n; i++)
//                {
//                    if(loadingLibraryStop)
//                        return;
//                    do
//                    {
//                        if(loadingLibraryStop)
//                            return;
//                        index = XMath::rand(0, n);
//                    }
//                    while (index_arr[index] != 0);
//                    index_arr[index] = 1;
//                    auto item = cachedItems.value(index);
//                    if((item.type == LibraryListItemType::VR && SettingsHandler::getShowVRInLibraryView()) ||
//                        (item.type != LibraryListItemType::VR && item.type != LibraryListItemType::PlaylistInternal))
//                        randomized.push_back(cachedItems.value(index));
//                }
//                _playListViewModel->populate(randomized);
//                libraryList->setModel(_playListViewModel);
//                emit randomizeComplete();
//            });
//        }
    }

//    if(sortMode != LibrarySortMode::NONE)
//    {
//        if(libraryList->model() == _playListViewModel)
//            libraryList->setModel(_librarySortFilterProxyModel);
//    }

    _librarySortFilterProxyModel->setSortMode(sortMode);
    if(sortMode != LibrarySortMode::RANDOM) {
        randomizeLibraryButton->hide();
    } else if(!isPlaylistMode()) {
        randomizeLibraryButton->show();
    }
    toggleLibraryLoading(false);
    setCurrentLibraryRow(0);
}

//void MainWindow::onRandomizeComplete() {
    //randomizeLibraryButton->show();
    //toggleLibraryLoading(false);
    //setCurrentLibraryRow(0);
//}

void MainWindow::on_actionChange_theme_triggered()
{
    QFileInfo selectedThemeInfo(XTPSettings::getSelectedTheme());
    QString selectedTheme = QFileDialog::getOpenFileName(this, "Choose XTP theme", selectedThemeInfo.absoluteDir().absolutePath(), "CSS Files (*.css)");
    if(!selectedTheme.isEmpty())
    {
        XTPSettings::setSelectedTheme(selectedTheme);
        loadTheme(selectedTheme);
    }
}

void MainWindow::loadTheme(QString cssFilePath)
{
    QFile file(cssFilePath);
    if(file.exists())
    {
        file.open(QFile::ReadOnly);
        QString styleSheet = QLatin1String(file.readAll());
        if(!styleSheet.isEmpty())
            setStyleSheet(styleSheet);
        else
            setStyleSheet("");
    }
    else
        setStyleSheet("");
}

void MainWindow::on_actionChange_current_deo_script_triggered()
{
    changeDeoFunscript();
}

void MainWindow::on_settingsButton_clicked()
{
    on_actionSettings_triggered();
}

void MainWindow::on_loopToggleButton_toggled(bool checked)
{
    m_xtengine->syncHandler()->setStandAloneLoop(false);
    if (checked)
    {
        connect(_playerControlsFrame, &PlayerControls::loopRangeChanged, this, &MainWindow::onLoopRange_valueChanged);
        videoHandler->setRepeat(-1);
        auto item = XMediaStateHandler::getPlaying();
        if(item && item->metadata.lastLoopStart > -1 && item->metadata.lastLoopEnd > item->metadata.lastLoopStart)
        {
            QTimer::singleShot(250, this, [this, item]() {
                _playerControlsFrame->setStartLoop(item->metadata.lastLoopStart);
                _playerControlsFrame->setEndLoop(item->metadata.lastLoopEnd);
            });
//            qint64 sliderToVideoPosition = XMath::mapRange(libraryListItemMetaData.lastLoopStart,  (qint64)0, (qint64)100, (qint64)0, videoHandler->duration());
//            videoHandler->setPosition(sliderToVideoPosition +100);
        }
        else if(item)
        {
            //qint64 videoToSliderPosition = XMath::mapRange(videoHandler->position(),  (qint64)0, videoHandler->duration(), (qint64)0, (qint64)100);
            updateMetaData(item);
            _playerControlsFrame->setStartLoop(mediaPosition());
        }
        //_playerControlsFrame->setLoopMinimumRange(1000);
    }
    else
    {
        on_media_positionChanged(videoHandler->position());
        disconnect(_playerControlsFrame, &PlayerControls::loopRangeChanged, this, &MainWindow::onLoopRange_valueChanged);
        qint64 position = videoHandler->position();
        videoHandler->setRepeat();
        videoHandler->setPosition(position);
        //_playerControlsFrame->setLoopMinimumRange(0);
    }
}
// TODO: move to XMedia class
qint64 MainWindow::mediaPosition() {
    return m_xtengine->syncHandler()->isPlayingStandAlone() ? m_xtengine->syncHandler()->getFunscriptTime() : videoHandler->position();
}
qint64 MainWindow::mediaDuration() {
    return m_xtengine->syncHandler()->isPlayingStandAlone() ? m_xtengine->syncHandler()->getFunscriptMax() : videoHandler->duration();
}

QString MainWindow::getPlaylistName(bool newPlaylist)
{
    bool ok;
    QString playlistName = nullptr;
    // In full screen, parent the dialog to a widget inside the video window so it
    // stays on top of the video instead of behind it.
    QWidget* dialogParent = FullScreenModalDialog::dialogParent(this);
    if(newPlaylist)
        playlistName = PlaylistDialog::getNewPlaylist(dialogParent, &ok);
    else
    {
        LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
        playlistName = PlaylistDialog::renamePlaylist(dialogParent, selectedFileListItem.nameNoExtension, &ok);
    }

    if(newPlaylist && ok)
    {
        auto item = m_xtengine->mediaLibraryHandler()->findItemByNameNoExtension(playlistName);
        if(!item)
        {
            SettingsHandler::addNewPlaylist(playlistName);
            m_xtengine->mediaLibraryHandler()->setupPlaylistItem(playlistName);
        }
        else
        {
            DialogHandler::MessageBox(this, (tr("Playlist '") + playlistName + tr("' already exists.\nPlease choose another name.")), XLogLevel::Critical);
        }
    }
    return ok ? playlistName : nullptr;
}

void MainWindow::addSelectedLibraryItemToPlaylist(QString playlistName, LibraryListItem27 item)
{
    SettingsHandler::addToPlaylist(playlistName, item);
}
bool MainWindow::isPlaylistMode() {
    return !selectedPlaylistName.isEmpty();
}
void MainWindow::loadPlaylistIntoLibrary(QString playlistName, bool autoPlay)
{
    if(!thumbProcessIsRunning)
    {
            if(isLibraryLoading())
            {
                DialogHandler::MessageBox(this, tr("Please wait for the library to finish processing..."), XLogLevel::Warning);
                return;
            }
            toggleLibraryLoading(true);
            onLibraryLoadingStatusChange("Loading playlist...");

            loadingLibraryFuture = QtConcurrent::run([this, playlistName, autoPlay]() {
                emit backgroundProcessStateChange("Loading playlist", -1);
                selectedPlaylistName = playlistName;
                auto playlist = m_xtengine->mediaLibraryHandler()->getPlaylist(selectedPlaylistName);
                _playListViewModel->populate(playlist);
                libraryList->setModel(_playListViewModel);
                if(autoPlay)
                {
                    emit playlistLoaded(playlist.first());
                }
                else
                {
                    emit playlistLoaded();
                }

                emit backgroundProcessStateChange(nullptr, -1);
            });
    }
    else
        DialogHandler::MessageBox(this, tr("Please wait for thumbnails to fully load!"), XLogLevel::Warning);
}
void MainWindow::onPlaylistLoaded(LibraryListItem27 autoPlayItem) {
    backLibraryButton->show();
    editPlaylistButton->show();
    librarySortGroup->setEnabled(false);
    libraryFilterLineEdit->hide();
    libraryFilterTagsButton->hide();
    libraryFilterLineEditClear->hide();
    randomizeLibraryButton->hide();
    //changeLibraryDisplayMode(SettingsHandler::getLibraryView());
    //resizeThumbs(SettingsHandler::getThumbSize());
    //sortLibraryList(LibrarySortMode::NONE);
    toggleLibraryLoading(false);
    setCurrentLibraryRow(0);
    if(!autoPlayItem.path.isEmpty())
    {
        emit stopAndPlayVideo(autoPlayItem);
    }
}
void MainWindow::backToMainLibrary()
{
    if(_editPlaylistMode)
    {
        QMessageBox::StandardButton reply;
        reply = QMessageBox::question(this, tr("WARNING!"), tr("You are currently editing a playlist. Cancel all changes?"),
                                      QMessageBox::Yes|QMessageBox::No);
        if (reply == QMessageBox::Yes)
            cancelEditPlaylist();
        else
            return;
    }
    selectedPlaylistName = nullptr;
//    if(cachedLibraryWidgetItems.length() == 0)
//        m_xtengine->mediaLibraryHandler()->loadLibraryAsync();
//    else
//    {
        if(!isLibraryLoading())
        {
            //disconnect(libraryList, &QListWidget::itemChanged, 0, 0);
            toggleLibraryLoading(true);
            onLibraryLoadingStatusChange("Loading library...");
            loadingLibraryFuture = QtConcurrent::run([this]() {
                _playListViewModel->dePopulate();
                libraryList->setModel(_librarySortFilterProxyModel);
                emit backFromPlaylistLoaded();
            });
        }
    //}
}

void MainWindow::onBackFromPlaylistLoaded() {
    backLibraryButton->hide();
    editPlaylistButton->hide();
    savePlaylistButton->hide();
    cancelEditPlaylistButton->hide();
    libraryFilterLineEdit->show();
    libraryFilterTagsButton->show();
    libraryFilterLineEditClear->show();
    if(SettingsHandler::getLibrarySortMode() == LibrarySortMode::RANDOM)
        randomizeLibraryButton->show();
    libraryList->setDragEnabled(false);
    //sortLibraryList(SettingsHandler::getLibrarySortMode());
    toggleLibraryLoading(false);
    setCurrentLibraryRow(0);
}

void MainWindow::savePlaylist()
{
    QScroller::grabGesture(libraryList->viewport(), QScroller::LeftMouseButtonGesture);
    QList<LibraryListItem27> libraryItems = _playListViewModel->getPopulated();
    SettingsHandler::updatePlaylist(selectedPlaylistName, libraryItems);
    savePlaylistButton->hide();
    editPlaylistButton->show();
    cancelEditPlaylistButton->hide();
    _editPlaylistMode = false;
    changeLibraryDisplayMode(SettingsHandler::getLibraryView());
    _playListViewModel->clearOverRideThumbSize();
}
void MainWindow::editPlaylist()
{
    QScroller::grabGesture(libraryList->viewport(), QScroller::MiddleMouseButtonGesture);
    _editPlaylistMode = true;
    savePlaylistButton->show();
    cancelEditPlaylistButton->show();
    editPlaylistButton->hide();
    changeLibraryDisplayMode(LibraryView::List);
    if(SettingsHandler::getThumbSize() > 75)
    {
//        changeLibraryDisplayMode(LibraryView::List);
        _playListViewModel->overRideThumbSize(75);
    }
//    else
//    {
//    }
    _playListViewModel->setDragEnabled(true);
    libraryList->setDragEnabled(true);
    libraryList->setDragDropMode(QAbstractItemView::InternalMove);
    libraryList->setDefaultDropAction(Qt::MoveAction);
    libraryList->setMovement(QListWidget::Movement::Snap);
    libraryList->setDragDropOverwriteMode(false);
    libraryList->setDropIndicatorShown(true);

}
void MainWindow::cancelEditPlaylist()
{
    _editPlaylistMode = false;
    QScroller::grabGesture(libraryList->viewport(), QScroller::LeftMouseButtonGesture);
    savePlaylistButton->hide();
    cancelEditPlaylistButton->hide();
    editPlaylistButton->show();
    changeLibraryDisplayMode(SettingsHandler::getLibraryView());
    _playListViewModel->clearOverRideThumbSize();
    _playListViewModel->setDragEnabled(false);
    libraryList->setDragEnabled(false);
    libraryList->setMovement(QListWidget::Movement::Static);
    auto playlist = m_xtengine->mediaLibraryHandler()->getPlaylist(selectedPlaylistName);
    _playListViewModel->populate(playlist);
}

void MainWindow::removeFromPlaylist()
{
    auto selectedItem = libraryList->selectedItem();
    _playListViewModel->removeItem(selectedItem);
    savePlaylistButton->show();
    editPlaylistButton->hide();
    cancelEditPlaylistButton->show();
}
void MainWindow::renamePlaylist()
{
    QString renamedPlaylistName = getPlaylistName(false);
    if(renamedPlaylistName != nullptr)
    {
        LibraryListItem27 playlist = libraryList->selectedItem();
        if(!playlist.ID.isEmpty())
        {
            auto playlists = SettingsHandler::getPlaylists();
            auto storedPlaylist = playlists.value(playlist.nameNoExtension);
            deleteSelectedPlaylist();
            SettingsHandler::updatePlaylist(renamedPlaylistName, storedPlaylist);
            m_xtengine->mediaLibraryHandler()->setupPlaylistItem(renamedPlaylistName);
        }
        else if(playlist.nameNoExtension != renamedPlaylistName)
        {
            DialogHandler::MessageBox(this, (tr("Playlist '") + renamedPlaylistName + tr("' already exists.\nPlease choose another name.")), XLogLevel::Critical);
        }
    }

}
void MainWindow::deleteSelectedPlaylist()
{
    LibraryListItem27 selectedFileListItem = libraryList->selectedItem();
    SettingsHandler::deletePlaylist(selectedFileListItem.nameNoExtension);

    m_xtengine->mediaLibraryHandler()->removeFromCache(selectedFileListItem);
}

// Returns true if a dolphin process is currently running (used to decide
// whether to open a new tab in an existing window).
static bool dolphinProcessRunning()
{
    QProcess pgrep;
    pgrep.start("pgrep", QStringList() << "-x" << "dolphin");
    pgrep.waitForFinished(1000);
    return pgrep.exitStatus() == QProcess::NormalExit && pgrep.exitCode() == 0;
}

// The --tab option only exists in newer dolphin versions, so check the
// installed build's help output once and cache the result.
static bool dolphinSupportsTabOption()
{
    static bool supported = []() {
        QProcess help;
        help.start("dolphin", QStringList() << "--help");
        if(!help.waitForFinished(3000))
            return false;
        // "--tab " (trailing space) so it doesn't match --tabbar, which
        // older versions have.
        return QString::fromLocal8Bit(help.readAllStandardOutput()).contains("--tab ");
    }();
    return supported;
}

void MainWindow::showInGraphicalShell(QString path)
{
    const QFileInfo fileInfo(path);
    // Mac, Window, linux support folder or file.
#if defined(Q_OS_WIN)
    QStringList args;
    if (!fileInfo.isDir())
        args << "/select,";
    args << QDir::toNativeSeparators(path);
    if (QProcess::startDetached("explorer", args))
        return;
#elif defined(Q_OS_MAC)
    QStringList scriptArgs;
    scriptArgs << QLatin1String("-e")
               << QString::fromLatin1("tell application \"Finder\" to reveal POSIX file \"%1\"")
                                     .arg(fileInfo.canonicalFilePath());
    QProcess::execute(QLatin1String("/usr/bin/osascript"), scriptArgs);
    scriptArgs.clear();
    scriptArgs << QLatin1String("-e")
               << QLatin1String("tell application \"Finder\" to activate");
    QProcess::execute(QLatin1String("/usr/bin/osascript"), scriptArgs);
#elif defined(Q_OS_LINUX)
    // The app may be deployed with its own Qt (e.g. AppImage), in which
    // case LD_LIBRARY_PATH & friends point at the app's Qt libraries.
    // Launching a system file manager with that environment makes it load
    // a mix of the system's and the app's Qt libraries, crashing it with
    // "symbol lookup error" - so strip those variables for the child.
    const QStringList appEnvVars = { "LD_LIBRARY_PATH", "LD_PRELOAD",
        "QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH", "QT_PLUGIN_INCLUDE_PATH",
        "QML2_IMPORT_PATH", "QML_IMPORT_PATH" };

    // QProcess::startDetached() cannot take a custom environment, so wrap
    // the command in `env -u VAR` (coreutils, present on all Linux systems)
    // to strip the app's Qt deployment variables for the child.
    auto launchDetached = [this, &appEnvVars](const QString& program, const QStringList& args) {
        QStringList envArgs;
        for(const QString& var : appEnvVars)
            envArgs << "-u" << var;
        envArgs << program << args;
        if(!QProcess::startDetached("env", envArgs))
            DialogHandler::Dialog(this, "Error opening file");
    };

    if (fileInfo.isDir())
    {
        launchDetached("xdg-open", QStringList() << fileInfo.filePath());
    }
    else
    {
        // Open the file manager with the file selected. The major file
        // managers all support a "--select" argument:
        //   nautilus (GNOME), dolphin (KDE/Plasma), thunar (XFCE),
        //   caja (MATE), nemo (Cinnamon)
        const QString filePath = fileInfo.absoluteFilePath();
        const QString session = qEnvironmentVariable("XDG_CURRENT_DESKTOP",
                                                     qEnvironmentVariable("DESKTOP_SESSION")).toLower();
        struct { const char* session; const char* binary; } knownFileManagers[] = {
            { "gnome", "nautilus" },
            { "gnome-classic", "nautilus" },
            { "unity", "nautilus" },
            { "kde", "dolphin" },
            { "plasma", "dolphin" },
            { "xfce", "thunar" },
            { "mate", "caja" },
            { "cinnamon", "nemo" },
            { "budgie", "nemo" },
        };
        QString fileManager;
        // XDG_CURRENT_DESKTOP can hold multiple colon-separated entries.
        foreach(const QString part, session.split(':'))
        {
            const QString trimmed = part.trimmed();
            for(const auto& fm : knownFileManagers)
            {
                if(trimmed == fm.session && !QStandardPaths::findExecutable(fm.binary).isEmpty())
                {
                    fileManager = fm.binary;
                    break;
                }
            }
            if(!fileManager.isEmpty())
                break;
        }
        // No session match: fall back to whichever known file manager is installed.
        if(fileManager.isEmpty())
        {
            const QStringList candidates = { "nautilus", "dolphin", "thunar", "caja", "nemo" };
            foreach(const QString candidate, candidates)
            {
                if(!QStandardPaths::findExecutable(candidate).isEmpty())
                {
                    fileManager = candidate;
                    break;
                }
            }
        }
        if(!fileManager.isEmpty())
        {
            QStringList args;
            if(fileManager == "dolphin" && dolphinProcessRunning() && dolphinSupportsTabOption())
            {
                // A dolphin window is already open: add a new tab to the
                // existing window instead of opening another one. Dolphin's
                // --tab only takes a folder, so the file can't be selected
                // this way.
                args << "--tab" << fileInfo.path();
            }
            else
            {
                args << "--select" <<  "--new-window" << filePath;
            }
            launchDetached(fileManager, args);
        }
        else
        {
            // No known file manager found: open the containing directory.
            launchDetached("xdg-open", QStringList() << fileInfo.path());
        }
    }
#endif
}

void MainWindow::skipToMoneyShot()
{

    if(SettingsHandler::getSkipToMoneyShotPlaysFunscript() && !SettingsHandler::getSkipToMoneyShotSkipsVideo())
        return;
    if(videoHandler->isPlaying() ||  (m_xtengine->connectionHandler()->getSelectedInputConnection() && m_xtengine->connectionHandler()->getSelectedInputConnection()->isPlaying()))
    {
        if(videoHandler->isPlaying()) {
            if(_playerControlsFrame->getAutoLoop())
                _playerControlsFrame->SetLoop(false);
            //LibraryListItem27 selectedLibraryListItem27 = playingLibraryListItem();
            auto item = XMediaStateHandler::getPlaying();
            if (item && item->metadata.moneyShotMillis > -1 && item->metadata.moneyShotMillis < videoHandler->duration())
            {
                videoHandler->setPosition(item->metadata.moneyShotMillis);
            }
            else
            {
                videoHandler->setPosition(videoHandler->duration() - (videoHandler->duration() * .1));
            }
        } else if(m_xtengine->connectionHandler()->getSelectedInputConnection() && m_xtengine->connectionHandler()->getSelectedInputConnection()->isPlaying()) {
//            InputDevicePacket currentPacket = m_xtengine->connectionHandler()->getSelectedInputDevice()->getCurrentPacket();
//            auto libraryListItemMetaData = SettingsHandler::getLibraryListItemMetaData(currentPacket.path);
//            InputDevicePacket packet =
//            {
//                nullptr,
//                0,
//                libraryListItemMetaData.moneyShotMillis,
//                1,
//                0
//           };
//            if (libraryListItemMetaData.moneyShotMillis > -1 && libraryListItemMetaData.moneyShotMillis < currentPacket.duration)
//            {
//                m_xtengine->connectionHandler()->getSelectedInputDevice()->sendPacket(packet);
//            }
//            else
//            {
//                packet.currentTime = currentPacket.duration - (currentPacket.duration * .1);
//                m_xtengine->connectionHandler()->getSelectedInputDevice()->sendPacket(packet);
//            }
        }
    }
}

void MainWindow::skipToNextAction()
{
    if(m_xtengine->syncHandler()->isPlayingInternal())
    {
        if(_playerControlsFrame->getAutoLoop())
            _playerControlsFrame->SetLoop(false);
        qint64 nextActionMillis = m_xtengine->syncHandler()->getFunscriptNext();
        if(nextActionMillis > 1500)
        {
            if(videoHandler->isPlaying())
            {
                videoHandler->setPosition(nextActionMillis - 1000);
            }
            else if(m_xtengine->syncHandler()->isPlayingStandAlone())
            {
                m_xtengine->syncHandler()->setFunscriptTime(nextActionMillis - 1000);
            }
        }
    }
}

void MainWindow::on_actionReload_theme_triggered()
{
    loadTheme(XTPSettings::getSelectedTheme());
}

void MainWindow::on_actionStored_DLNA_links_triggered()
{
    _dlnaScriptLinksDialog->showDialog();
}

void MainWindow::on_actionCleanMetadata_triggered()
{
    if(DialogHandler::Dialog(this, "This will compare the metadata with the currently loaded libraries\nand delete any that do not exists any more.\nDO NOT RUN unless you have all your media currently loaded!") == QDialog::Accepted)
    {
        if(!m_xtengine->mediaLibraryHandler()->isLibraryProcessing() &&
            !m_xtengine->mediaLibraryHandler()->metadataProcessing() &&
            !m_xtengine->mediaLibraryHandler()->thumbProcessRunning())
        {
            m_xtengine->mediaLibraryHandler()->startMetadataCleanProcess();
        } else {
            DialogHandler::MessageBox(this, tr("Please wait for the current media process has\nfinished before running a metadata process."), XLogLevel::Warning);
        }
    }
}

void MainWindow::on_actionUpdateMetadata_triggered()
{
    if(DialogHandler::Dialog(this, "This will set metadata using the algrorith on first scan.\nAdding smart tags and mfs tags based on the scan.\nIt will not change any user tags set by you.") == QDialog::Accepted)
    {
        if(!m_xtengine->mediaLibraryHandler()->isLibraryProcessing() &&
            !m_xtengine->mediaLibraryHandler()->metadataProcessing() &&
            !m_xtengine->mediaLibraryHandler()->thumbProcessRunning())
        {
            m_xtengine->mediaLibraryHandler()->startMetadataProcess(true);
        } else {
            DialogHandler::MessageBox(this, tr("Please wait for the current media process has\nfinished before running a metadata process."), XLogLevel::Warning);
        }
    }
}

void MainWindow::on_action_hover()
{
    QAction* act = static_cast<QAction*>(QObject::sender());
    QToolTip::showText(QCursor::pos(), act->toolTip(), act->parentWidget());
}

