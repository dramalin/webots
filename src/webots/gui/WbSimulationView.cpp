// Copyright 1996-2024 Cyberbotics Ltd.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "WbSimulationView.hpp"

#include "WbActionManager.hpp"
#include "WbApplication.hpp"
#include "WbContextMenuGenerator.hpp"
#include "WbControlledWorld.hpp"
#include "WbDockTitleBar.hpp"
#include "WbFluentStyle.hpp"
#include "WbLog.hpp"
#include "WbMainWindow.hpp"
#include "WbMessageBox.hpp"
#include "WbNodeUtilities.hpp"
#include "WbPreferences.hpp"
#include "WbProject.hpp"
#include "WbRobot.hpp"
#include "WbSceneTree.hpp"
#include "WbSelection.hpp"
#include "WbSimulationState.hpp"
#include "WbSimulationStateIndicator.hpp"
#include "WbSimulationWorld.hpp"
#include "WbSolid.hpp"
#include "WbSoundEngine.hpp"
#include "WbStandardPaths.hpp"
#include "WbSysInfo.hpp"
#include "WbVideoRecorder.hpp"
#include "WbView3D.hpp"
#include "WbViewpoint.hpp"
#include "WbWorld.hpp"
#include "WbWorldInfo.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPlatformSurfaceEvent>
#include <QtGui/QRegion>
#include <QtGui/QResizeEvent>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QMenu>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

enum { HIDE, SHOW };
enum { VIEW3D, MESSAGE };

WbSimulationView::WbSimulationView(QWidget *parent, const QString &toolBarAlign) :
  QWidget(parent),
  mIsScreenshotRequestedFromGui(false),
  mIsDecorationVisible(true),
  mPlayAnchor(NULL),
  mToolBarExtensionMenu(NULL),
  mSelection(new WbSelection()),
  mSplitter(new QSplitter()),
  mSceneTree(new WbSceneTree(mSplitter)),
  mSplitterStatus(0),
  mRealTimeButton(NULL),
  mPauseButton(NULL),
  mFastButton(NULL),
  mMaximizeButton(NULL),
  mIsToolBarCompact(false),
  mToolBarLabelledWidth(0),
  mToolBarCompactWidth(0),
  mIsView3DMaskDecorated(false),
  mCaptureAction(NULL),
  mIsRecording(false),
  mSupervisorMovieRecordingEnabled(false) {
  // add container widget to 'hide' the black window by forcing it to
  // have the same position of the rendering window
  QWidget *const view3DVideoResizeWidget = new QWidget(mSplitter);
  mView3D = new WbView3D;
  mView3DContainer = QWidget::createWindowContainer(mView3D, view3DVideoResizeWidget);
  mView3DContainer->setMinimumSize(mView3D->minimumSize());
  mView3D->setParentWidget(mView3DContainer);
  mView3DContainer->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(mView3D, &WbView3D::contextMenuRequested, this, &WbSimulationView::showMenu);

  // it is preferable to resize the mView3DContainer instead of the mView3D
  // when creating a video so that the black window always has exactly the
  // same position than the rendering window
  // but we have to add some special stretching factor during the video
  // recording to fill the remaining available space otherwise the
  // toolbar and scene tree will be automatically resized as well
  mView3DResizeLayout = new QGridLayout(view3DVideoResizeWidget);
  mView3DResizeLayout->setSpacing(0);
  mView3DResizeLayout->setContentsMargins(0, 0, 0, 0);
  mView3DResizeLayout->addWidget(mView3DContainer, 0, 0);
  setView3DResizeStretch(false);

  // central widget
  mSplitter->setObjectName("horizontalSplitter");
  mSplitter->addWidget(mSceneTree);
  mSplitter->addWidget(view3DVideoResizeWidget);
  mSplitter->setStretchFactor(0, 0);
  mSplitter->setStretchFactor(1, 1);
  QList<int> initialSplitterSizes;
  initialSplitterSizes << 0 << (mSceneTree->sizeHint().width() + view3DVideoResizeWidget->sizeHint().width());
  mSplitter->setSizes(initialSplitterSizes);

  mShowSceneTreeButton = new QToolButton(this);
  mShowSceneTreeButton->setObjectName("menuButton");
  mShowSceneTreeButton->setFocusPolicy(Qt::ClickFocus);
  connect(mShowSceneTreeButton, &QToolButton::pressed, this, &WbSimulationView::toggleSceneTreeVisibility);

  // main objects
  createActions();
  mTitleBar = new WbDockTitleBar(false, this);
  mToolBar = WbFluentStyle::isEnabled() ? createFluentToolBar() : createToolBar();
  mNeedToRestoreBlackRenderingOverlay = false;
  mNeedToRestoreRendering = false;

  // top level layout
  QVBoxLayout *vlayout = new QVBoxLayout(this);
  vlayout->setSpacing(0);
  vlayout->setContentsMargins(0, 0, 0, 0);
  if (WbFluentStyle::isEnabled()) {
    // the toolbar moves to the window level (WbMainWindow) and its maximize button replaces the title bar;
    // the scene tree and the 3D view become two cards separated by the splitter handle
    mTitleBar->hide();
    mSceneTree->setObjectName("fluentCard");
    mSceneTree->setAttribute(Qt::WA_StyledBackground);
    mSceneTree->layout()->setContentsMargins(4, 4, 4, 4);
    view3DVideoResizeWidget->setObjectName("fluentCard");
    view3DVideoResizeWidget->setAttribute(Qt::WA_StyledBackground);
    // the native 3D window can't be rounded by the style sheet: clip it to the card corners when its size changes
    // (not on WbView3D::resized, which every expose emits: on Windows, setting the mask exposes the window again)
    mView3DContainer->installEventFilter(this);
    mView3D->installEventFilter(this);
    // the labelled buttons become icon-only when the toolbar is too narrow
    mToolBar->installEventFilter(this);
  } else {
    vlayout->addWidget(mTitleBar, 0);
    if (toolBarAlign == "center") {
      QHBoxLayout *hlayout = new QHBoxLayout();
      hlayout->addWidget(mToolBar);
      vlayout->addLayout(hlayout, 0);
    } else  // assuming left alignment
      vlayout->addWidget(mToolBar);
  }
  vlayout->addWidget(mSplitter, 1);

  const WbSimulationState *state = WbSimulationState::instance();

  //  show a black screen if rendering is turned off
  if (!state->isRendering())
    renderABlackScreen();

  connect(mTitleBar, &WbDockTitleBar::closeClicked, this, &WbSimulationView::hide);
  connect(mTitleBar, &WbDockTitleBar::maximizeClicked, this, &WbSimulationView::needsMaximize);
  connect(mTitleBar, &WbDockTitleBar::minimizeClicked, this, &WbSimulationView::needsMinimize);
  connect(mSplitter, &QSplitter::splitterMoved, this, &WbSimulationView::needsActionsUpdate);
  connect(WbActionManager::instance()->action(WbAction::STEP), &QAction::triggered, mView3D, &WbView3D::unleashAndClean);
  connect(WbActionManager::instance()->action(WbAction::DISABLE_RENDERING), &QAction::triggered, this,
          &WbSimulationView::disableRendering);
  connect(mView3D, &WbView3D::applicationActionsUpdateRequested, mSceneTree, &WbSceneTree::updateApplicationActions);

  // video recording
  mRecordingTimer = new QTimer(this);
  connect(mRecordingTimer, &QTimer::timeout, this, &WbSimulationView::toggleRecordingIcon);
  connect(WbApplication::instance(), &WbApplication::requestScreenshot, this, &WbSimulationView::takeScreenshotAndSaveAs);
  connect(WbApplication::instance(), SIGNAL(videoCaptureStarted(const QString &, int, int, int, int, int, bool)), this,
          SLOT(startVideoCapture(const QString &, int, int, int, int, int, bool)));
  connect(WbApplication::instance(), &WbApplication::videoCaptureStopped, this, &WbSimulationView::stopVideoCapture);
  connect(WbVideoRecorder::instance(), &WbVideoRecorder::videoCreationStatusChanged, WbApplication::instance(),
          &WbApplication::videoCreationStatusChanged);

  WbMainWindow *mainWindow = dynamic_cast<WbMainWindow *>(parent);
  assert(mainWindow);
  WbVideoRecorder::setMainWindow(mainWindow);
  mWasMinimized = false;
}

WbSimulationView::~WbSimulationView() {
  // explicitly delete scene tree and 3D view before the selection
  delete mSceneTree;
  mSceneTree = NULL;

  delete mView3D;
  mView3D = NULL;

  delete mSelection;
}

QToolBar *WbSimulationView::createToolBar() {
  mToolBar = new QToolBar(this);

  WbActionManager *manager = WbActionManager::instance();

  mToolBar->addWidget(mShowSceneTreeButton);

  QAction *action = manager->action(WbAction::ADD_NEW);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  mToolBar->addSeparator();

  action = manager->action(WbAction::RESTORE_VIEWPOINT);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  action = manager->action(WbAction::VIEW_MENU);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");
  QToolButton *viewMenuButton = dynamic_cast<QToolButton *>(mToolBar->widgetForAction(action));
  viewMenuButton->setPopupMode(QToolButton::InstantPopup);
  QMenu *viewMenu = new QMenu(viewMenuButton);
  viewMenu->addAction(manager->action(WbAction::EAST_VIEW));
  viewMenu->addAction(manager->action(WbAction::WEST_VIEW));
  viewMenu->addAction(manager->action(WbAction::NORTH_VIEW));
  viewMenu->addAction(manager->action(WbAction::SOUTH_VIEW));
  viewMenu->addAction(manager->action(WbAction::TOP_VIEW));
  viewMenu->addAction(manager->action(WbAction::BOTTOM_VIEW));
  viewMenuButton->setMenu(viewMenu);

  mToolBar->addSeparator();

  mToolBarExtensionMenu = mToolBar->findChild<QMenu *>();
  connect(mToolBarExtensionMenu, &QMenu::aboutToShow, this, &WbSimulationView::hideInappropriateToolBarItems);

  action = manager->action(WbAction::OPEN_WORLD);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  action = manager->action(WbAction::SAVE_WORLD);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  action = manager->action(WbAction::RELOAD_WORLD);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  mToolBar->addSeparator();

  mToolBar->addWidget(new WbSimulationStateIndicator(mToolBar));

  action = manager->action(WbAction::RESET_SIMULATION);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  action = manager->action(WbAction::STEP);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  action = mPlayAnchor = new QAction(this);  // anchor to help replacing actions
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("invisibleButton");
  mToolBar->widgetForAction(action)->setVisible("false");

  updatePlayButtons();
  connect(WbApplication::instance(), &WbApplication::postWorldLoaded, this, &WbSimulationView::updatePlayButtons);
  connect(WbSimulationState::instance(), &WbSimulationState::modeChanged, this, &WbSimulationView::updatePlayButtons);

  action = manager->action(WbAction::RENDERING);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  WbActionManager::instance()->updateRenderingButton();
  connect(WbSimulationState::instance(), &WbSimulationState::renderingStateChanged, this, &WbSimulationView::updateRendering);

  mToolBar->addSeparator();

  mToolBar->addAction(mTakeScreenshotAction);
  mToolBar->widgetForAction(mTakeScreenshotAction)->setObjectName("menuButton");

  mToolBar->addAction(mMovieAction);
  mToolBar->widgetForAction(mMovieAction)->setObjectName("menuButton");

  action = manager->action(WbAction::ANIMATION);
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("menuButton");

  mToolBar->addSeparator();

  action = mSoundAnchor = new QAction(this);  // anchor to help replacing actions
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("invisibleButton");
  mToolBar->widgetForAction(action)->setVisible("false");

  mSoundVolumeSlider = new QSlider(Qt::Horizontal, this);

  if (WbPreferences::instance()->value("Sound/mute", false).toBool())
    mSoundVolumeSlider->setSliderPosition(0);
  else
    mSoundVolumeSlider->setSliderPosition(WbPreferences::instance()->value("Sound/volume", 80).toInt());

  mSoundVolumeSlider->setFocusPolicy(Qt::ClickFocus);
  mSoundVolumeSlider->setFixedWidth(102);
  mToolBar->addWidget(mSoundVolumeSlider);
  connect(mSoundVolumeSlider, &QSlider::valueChanged, this, &WbSimulationView::updateSoundVolume);

  updateSoundButtons();

  return mToolBar;
}

QToolButton *WbSimulationView::addToolBarButton(QAction *action, const QString &label) {
  mToolBar->addAction(action);
  QToolButton *button = static_cast<QToolButton *>(mToolBar->widgetForAction(action));
  if (label.isEmpty())
    button->setObjectName("menuButton");
  else {
    // the tool button shows the icon text: the menus keep the action text
    action->setIconText(label);
    button->setObjectName("fluentTextButton");
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    mFluentTextButtons.append(button);
  }
  return button;
}

static QWidget *createToolBarSpacer(QWidget *parent) {
  QWidget *spacer = new QWidget(parent);
  spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  return spacer;
}

QToolButton *WbSimulationView::addFluentMenuButton(QAction *action, QMenu *menu) {
  QToolButton *button = addToolBarButton(action, action->text());
  button->setPopupMode(QToolButton::InstantPopup);
  button->setMenu(menu);
  // the style sheet makes room for the drop-down arrow
  button->setProperty("hasMenu", true);
  return button;
}

QMenu *WbSimulationView::createFluentViewMenu() {
  WbActionManager *manager = WbActionManager::instance();
  QMenu *menu = new QMenu(mToolBar);
  menu->addAction(manager->action(WbAction::RENDERING));
  menu->addAction(manager->action(WbAction::RESTORE_VIEWPOINT));
  menu->addSeparator();
  const QList<WbAction::WbActionKind> viewActions = {WbAction::EAST_VIEW,  WbAction::WEST_VIEW, WbAction::NORTH_VIEW,
                                                     WbAction::SOUTH_VIEW, WbAction::TOP_VIEW,  WbAction::BOTTOM_VIEW};
  foreach (const WbAction::WbActionKind kind, viewActions)
    menu->addAction(manager->action(kind));
  menu->addSeparator();
  menu->addAction(manager->action(WbAction::PERSPECTIVE_PROJECTION));
  menu->addAction(manager->action(WbAction::ORTHOGRAPHIC_PROJECTION));
  menu->addSeparator();
  menu->addAction(manager->action(WbAction::PLAIN_RENDERING));
  menu->addAction(manager->action(WbAction::WIREFRAME_RENDERING));
  menu->addSeparator();
  QMenu *optionalRenderingMenu = menu->addMenu(tr("&Optional Rendering"));
  const QList<WbAction::WbActionKind> optionalActions = {
    WbAction::COORDINATE_SYSTEM,    WbAction::BOUNDING_OBJECT,   WbAction::CONTACT_POINTS,
    WbAction::CONNECTOR_AXES,       WbAction::JOINT_AXES,        WbAction::RANGE_FINDER_FRUSTUMS,
    WbAction::LIDAR_RAYS_PATH,      WbAction::LIDAR_POINT_CLOUD, WbAction::CAMERA_FRUSTUM,
    WbAction::DISTANCE_SENSOR_RAYS, WbAction::LIGHT_SENSOR_RAYS, WbAction::LIGHT_POSITIONS,
    WbAction::PEN_PAINTING_RAYS,    WbAction::NORMALS,           WbAction::RADAR_FRUSTUMS,
    WbAction::SKIN_SKELETON};
  foreach (const WbAction::WbActionKind kind, optionalActions)
    optionalRenderingMenu->addAction(manager->action(kind));
  if (!WbSysInfo::environmentVariable("WEBOTS_DEBUG").isEmpty()) {
    optionalRenderingMenu->addSeparator();
    optionalRenderingMenu->addAction(manager->action(WbAction::BOUNDING_SPHERE));
    optionalRenderingMenu->addAction(manager->action(WbAction::PHYSICS_CLUSTERS));
  }
  // these optional renderings are selection dependent
  optionalRenderingMenu->addSeparator();
  optionalRenderingMenu->addAction(manager->action(WbAction::CENTER_OF_MASS));
  optionalRenderingMenu->addAction(manager->action(WbAction::CENTER_OF_BUOYANCY));
  optionalRenderingMenu->addAction(manager->action(WbAction::SUPPORT_POLYGON));
  return menu;
}

void WbSimulationView::updateCaptureAction(bool isRecording) {
  mIsRecording = isRecording;
  if (!mCaptureAction)
    return;
  QIcon icon("enabledIcons:screenshot_button.png");
  if (isRecording) {
    // the camera icon with a red recording dot in its lower right corner
    // the pixmap carries its device pixel ratio, so the painter works in icon pixels
    const QSize iconSize = mToolBar->iconSize();
    QPixmap pixmap = icon.pixmap(iconSize, mToolBar->devicePixelRatioF());
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#E5484D"));
    const int dotSize = iconSize.width() / 2;
    painter.drawEllipse(QRect(iconSize.width() - dotSize, iconSize.height() - dotSize, dotSize, dotSize));
    painter.end();
    icon = QIcon(pixmap);
  }
  mCaptureAction->setIcon(icon);
  mCaptureAction->setToolTip(isRecording ? tr("Recording a movie") : tr("Capture"));
}

QToolBar *WbSimulationView::createFluentToolBar() {
  mToolBar = new QToolBar(this);
  // the Fluent button style sizes the icons to 16 px
  mToolBar->setIconSize(QSize(16, 16));
  mToolBarExtensionMenu = mToolBar->findChild<QMenu *>();
  connect(mToolBarExtensionMenu, &QMenu::aboutToShow, this, &WbSimulationView::hideInappropriateToolBarItems);

  WbActionManager *manager = WbActionManager::instance();

  // left: files and nodes
  mToolBar->addWidget(mShowSceneTreeButton);
  addToolBarButton(manager->action(WbAction::OPEN_WORLD), tr("Open"));
  addToolBarButton(manager->action(WbAction::SAVE_WORLD), tr("Save"));
  addToolBarButton(manager->action(WbAction::RELOAD_WORLD), tr("Reload"));
  mToolBar->addSeparator();
  addToolBarButton(manager->action(WbAction::ADD_NEW), tr("Add node"));

  // centre: the play group, then the time and speed
  mToolBar->addWidget(createToolBarSpacer(mToolBar));
  QWidget *segment = new QWidget(mToolBar);
  segment->setObjectName("fluentSegment");
  segment->setAttribute(Qt::WA_StyledBackground);
  QHBoxLayout *segmentLayout = new QHBoxLayout(segment);
  segmentLayout->setContentsMargins(2, 2, 2, 2);
  segmentLayout->setSpacing(2);
  // the three play buttons stay in the group; updateFluentPlayButtons() shows two of them
  const QList<WbAction::WbActionKind> segmentActions = {WbAction::RESET_SIMULATION, WbAction::STEP, WbAction::REAL_TIME,
                                                        WbAction::PAUSE, WbAction::FAST};
  foreach (const WbAction::WbActionKind kind, segmentActions) {
    QAction *action = manager->action(kind);
    QToolButton *button = new QToolButton(segment);
    button->setDefaultAction(action);
    button->setObjectName("menuButton");
    button->setIconSize(mToolBar->iconSize());
    button->setFocusPolicy(Qt::NoFocus);
    segmentLayout->addWidget(button);
    if (kind == WbAction::REAL_TIME)
      mRealTimeButton = button;
    else if (kind == WbAction::PAUSE)
      mPauseButton = button;
    else if (kind == WbAction::FAST)
      mFastButton = button;
  }
  manager->action(WbAction::REAL_TIME)->setIconText(tr("Run"));
  manager->action(WbAction::PAUSE)->setIconText(tr("Pause"));
  mToolBar->addWidget(segment);
  mToolBar->addWidget(new WbSimulationStateIndicator(mToolBar));
  mToolBar->addWidget(createToolBarSpacer(mToolBar));

  updatePlayButtons();
  connect(WbApplication::instance(), &WbApplication::postWorldLoaded, this, &WbSimulationView::updatePlayButtons);
  connect(WbSimulationState::instance(), &WbSimulationState::modeChanged, this, &WbSimulationView::updatePlayButtons);
  // a tool button resets its icon from its action whenever the action changes (for example when it is enabled)
  connect(manager->action(WbAction::REAL_TIME), &QAction::changed, this, &WbSimulationView::updatePlayButtons);
  connect(manager->action(WbAction::PAUSE), &QAction::changed, this, &WbSimulationView::updatePlayButtons);
  connect(manager->action(WbAction::FAST), &QAction::changed, this, &WbSimulationView::updatePlayButtons);

  // right: the View and Capture menus, then sound, then the maximize button
  addFluentMenuButton(new QAction(QIcon("enabledIcons:rendering.png"), tr("View"), this), createFluentViewMenu());
  WbActionManager::instance()->updateRenderingButton();
  connect(WbSimulationState::instance(), &WbSimulationState::renderingStateChanged, this, &WbSimulationView::updateRendering);

  mCaptureAction = new QAction(QIcon("enabledIcons:screenshot_button.png"), tr("Capture"), this);
  QMenu *captureMenu = new QMenu(mToolBar);
  captureMenu->addAction(mTakeScreenshotAction);
  captureMenu->addAction(mMovieAction);
  captureMenu->addAction(manager->action(WbAction::ANIMATION));
  addFluentMenuButton(mCaptureAction, captureMenu);
  updateCaptureAction(mIsRecording);

  QAction *action = mSoundAnchor = new QAction(this);  // anchor to help replacing actions
  mToolBar->addAction(action);
  mToolBar->widgetForAction(action)->setObjectName("invisibleButton");
  mToolBar->widgetForAction(action)->setVisible(false);
  mSoundVolumeSlider = new QSlider(Qt::Horizontal, this);
  if (WbPreferences::instance()->value("Sound/mute", false).toBool())
    mSoundVolumeSlider->setSliderPosition(0);
  else
    mSoundVolumeSlider->setSliderPosition(WbPreferences::instance()->value("Sound/volume", 80).toInt());
  mSoundVolumeSlider->setFocusPolicy(Qt::ClickFocus);
  mSoundVolumeSlider->setFixedWidth(72);
  mToolBar->addWidget(mSoundVolumeSlider);
  connect(mSoundVolumeSlider, &QSlider::valueChanged, this, &WbSimulationView::updateSoundVolume);
  updateSoundButtons();

  // the simulation view title bar is hidden: its maximize button moves here
  mMaximizeButton = new QToolButton(mToolBar);
  mMaximizeButton->setObjectName("menuButton");
  mMaximizeButton->setFocusPolicy(Qt::ClickFocus);
  mMaximizeButton->setIconSize(mToolBar->iconSize());
  connect(mMaximizeButton, &QToolButton::clicked, this, [this]() {
    if (mTitleBar->isMaximized())
      emit needsMinimize();
    else
      emit needsMaximize();
  });
  mToolBar->addWidget(mMaximizeButton);
  setMaximized(false);

  return mToolBar;
}

void WbSimulationView::createActions() {
  QAction *action;

  action = mToggleView3DAction = new QAction(this);
  action->setCheckable(true);
  action->setChecked(true);
  action->setText(tr("3D View"));
  action->setStatusTip("Toggle the 3D View.");
  action->setShortcut(Qt::CTRL | Qt::Key_B);
  connect(action, &QAction::toggled, this, &WbSimulationView::updateVisibility);

  action = mToggleSceneTreeAction = new QAction(this);
  action->setCheckable(true);
  action->setChecked(true);
  action->setText(tr("Scene Tree"));
  action->setStatusTip("Toggle the scene tree.");
  action->setShortcut(Qt::CTRL | Qt::Key_T);
  connect(action, &QAction::toggled, this, &WbSimulationView::updateVisibility);

  updateSceneTreeActions(true);

  // TODO: for sure there is a clever location to do the following connections
  //       (this has nothing to do with a window)
  WbActionManager *manager = WbActionManager::instance();
  connect(manager->action(WbAction::PAUSE), &QAction::triggered, this, &WbSimulationView::pause);
  connect(manager->action(WbAction::STEP), &QAction::triggered, this, &WbSimulationView::step);
  connect(manager->action(WbAction::REAL_TIME), &QAction::triggered, this, &WbSimulationView::realTime);
  connect(manager->action(WbAction::FAST), &QAction::triggered, this, &WbSimulationView::fast);
  connect(manager->action(WbAction::RENDERING), &QAction::triggered, this, &WbSimulationView::toggleRendering);

  // add actions available in full-screen mode to the current widget
  // otherwise they will be automatically disabled when the toolbar is hidden
  addAction(manager->action(WbAction::PAUSE));
  addAction(manager->action(WbAction::STEP));
  addAction(manager->action(WbAction::REAL_TIME));
  addAction(manager->action(WbAction::FAST));
  addAction(manager->action(WbAction::RENDERING));
  addAction(manager->action(WbAction::DEL));
  addAction(manager->action(WbAction::MOVE_VIEWPOINT_TO_OBJECT));

  mMovieAction = new QAction(this);
  toggleMovieAction(false);

  mTakeScreenshotAction = manager->action(WbAction::TAKE_SCREENSHOT);
  connect(mTakeScreenshotAction, &QAction::triggered, this, &WbSimulationView::takeScreenshot);
  // so taking screenshots can be done in full-screen mode, when the toolbar is hidden
  addAction(mTakeScreenshotAction);

  connect(manager->action(WbAction::SOUND_UNMUTE), &QAction::triggered, this, &WbSimulationView::unmuteSound);
  connect(manager->action(WbAction::SOUND_MUTE), &QAction::triggered, this, &WbSimulationView::muteSound);
}

void WbSimulationView::setMaximized(bool maximized) {
  mTitleBar->setMaximized(maximized);
  if (mMaximizeButton) {
    mMaximizeButton->setIcon(
      QIcon(maximized ? "enabledIcons:dock_minimize_button.png" : "enabledIcons:dock_maximize_button.png"));
    mMaximizeButton->setToolTip(maximized ? tr("Restore the simulation view.") : tr("Maximize the simulation view."));
  }
}

void WbSimulationView::setDecorationVisible(bool visible) {
  static QList<QByteArray> previousState;

  if (visible) {
    restoreState(previousState);
    previousState.clear();
  } else
    previousState = saveState();

  mSceneTree->setVisible(visible);
  mToolBar->setVisible(visible);
  mTitleBar->setVisible(visible && !WbFluentStyle::isEnabled());
  mIsDecorationVisible = visible;
  if (WbFluentStyle::isEnabled())
    updateView3DMask();
}

void WbSimulationView::updateView3DMask() {
  const QSize size = mView3DContainer->size();
  // set the mask only when it changes: on Windows, setting it repaints the native window
  if (size == mView3DMaskSize && mIsDecorationVisible == mIsView3DMaskDecorated)
    return;
  mView3DMaskSize = size;
  mIsView3DMaskDecorated = mIsDecorationVisible;
  // full screen shows the 3D view without its card
  if (!mIsDecorationVisible) {
    mView3D->setMask(QRegion());
    return;
  }
  QPainterPath path;
  path.addRoundedRect(QRectF(QPointF(0, 0), size), 8, 8);
  mView3D->setMask(QRegion(path.toFillPolygon().toPolygon()));
}

bool WbSimulationView::eventFilter(QObject *watched, QEvent *event) {
  // Fluent layout only: the watched objects are the 3D view, its container and the toolbar
  if (watched == mView3DContainer && event->type() == QEvent::Resize) {
    // the container already has its new size, and resizes the 3D window to it after this event
    updateView3DMask();
  } else if (watched == mView3D && event->type() == QEvent::PlatformSurface &&
             static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated) {
    // a new native window doesn't have the mask yet
    mView3DMaskSize = QSize();
    updateView3DMask();
  } else if (watched == mToolBar && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest))
    updateFluentToolBarLabels();
  return QWidget::eventFilter(watched, event);
}

void WbSimulationView::updateFluentToolBarLabels() {
  // hysteresis: the labels come back only when they fit with some room, so that resizing doesn't make them blink
  static const int LABELS_HYSTERESIS = 24;
  if (!mToolBar->isVisible())
    return;  // not in its final place yet, or hidden in full screen
  if (mToolBarCompactWidth == 0) {
    // the first time the toolbar is laid out (polished by the style sheet): the window can't be narrower than the
    // icon-only toolbar, which then never needs the extension menu
    const bool wasCompact = mIsToolBarCompact;
    setFluentToolBarCompact(true);
    mToolBarCompactWidth = mToolBar->sizeHint().width();
    setFluentToolBarCompact(false);
    mToolBarLabelledWidth = mToolBar->sizeHint().width();
    setFluentToolBarCompact(wasCompact);
    QWidget *mainWindow = mToolBar->window();
    const QMargins margins = mainWindow->contentsMargins();
    // the time and speed labels may get wider while the simulation runs
    const int headroom = 8;
    mainWindow->setMinimumWidth(
      qMax(mainWindow->minimumSizeHint().width(), mToolBarCompactWidth + margins.left() + margins.right() + headroom));
  }
  const int width = mToolBar->width();
  if (!mIsToolBarCompact) {
    // the width of the labels changes with the Run and Pause labels
    mToolBarLabelledWidth = mToolBar->sizeHint().width();
    if (width < mToolBarLabelledWidth)
      setFluentToolBarCompact(true);
  } else if (width >= mToolBarLabelledWidth + LABELS_HYSTERESIS)
    setFluentToolBarCompact(false);
}

void WbSimulationView::setFluentToolBarCompact(bool compact) {
  if (compact == mIsToolBarCompact)
    return;
  mIsToolBarCompact = compact;
  // the style sheet packs the buttons of a compact toolbar closer, and its volume slider is shorter
  mToolBar->setProperty("compact", compact);
  mToolBar->style()->unpolish(mToolBar);
  mToolBar->style()->polish(mToolBar);
  // QToolBar reads its spacing and margins from the style on a style change only
  QEvent styleChange(QEvent::StyleChange);
  QCoreApplication::sendEvent(mToolBar, &styleChange);
  mSoundVolumeSlider->setFixedWidth(compact ? 64 : 72);
  const Qt::ToolButtonStyle labelStyle = compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon;
  foreach (QToolButton *button, mFluentTextButtons)
    button->setToolButtonStyle(labelStyle);
  const QList<QToolButton *> playButtons = {mRealTimeButton, mPauseButton, mFastButton};
  foreach (QToolButton *button, playButtons) {
    if (button->objectName() == "fluentAccentButton")
      button->setToolButtonStyle(labelStyle);
  }
}

bool WbSimulationView::isSceneTreeButtonStatusVisible() const {
  return mShowSceneTreeButton->property("state") == HIDE;
}

void WbSimulationView::updateSceneTreeActions(bool enabled) {
  if (enabled) {
    // side bar visible
    mShowSceneTreeButton->setStatusTip(tr("Hide the Scene Tree side bar."));
    mShowSceneTreeButton->setIcon(QIcon("enabledIcons:hide_side_bar.png"));
    mShowSceneTreeButton->setToolTip(mShowSceneTreeButton->statusTip());
    mShowSceneTreeButton->setProperty("state", HIDE);
  } else {
    // side bar hidden
    mShowSceneTreeButton->setStatusTip(tr("Show the Scene Tree side bar."));
    mShowSceneTreeButton->setIcon(QIcon("enabledIcons:show_side_bar.png"));
    mShowSceneTreeButton->setToolTip(mShowSceneTreeButton->statusTip());
    mShowSceneTreeButton->setProperty("state", SHOW);
  }

  mToggleSceneTreeAction->blockSignals(true);
  mToggleSceneTreeAction->setChecked(enabled);
  mToggleSceneTreeAction->blockSignals(false);
}

void WbSimulationView::updateToggleView3DAction(bool enabled) {
  mToggleView3DAction->blockSignals(true);
  mToggleView3DAction->setChecked(enabled);
  mToggleView3DAction->blockSignals(false);
}

void WbSimulationView::needsActionsUpdate(int position, int index) {
  static bool hidden = false;

  if (position == 0 && !hidden) {
    updateSceneTreeActions(false);
    hidden = true;
  } else if (position > 0 && hidden) {
    updateSceneTreeActions(true);
    hidden = false;
  }

  updateToggleView3DAction(mView3D->width() > 1);
}

void WbSimulationView::toggleSceneTreeVisibility() {
  static int lastSplitterPosition = -1;

  setUpdatesEnabled(false);

  bool show = (mShowSceneTreeButton->property("state") == SHOW);
  if (show) {
    // show scene tree
    if (lastSplitterPosition <= 0)
      lastSplitterPosition = mSceneTree->sizeHint().width();

    const int view3DWidth = mView3D->width();
    if (lastSplitterPosition >= view3DWidth)
      lastSplitterPosition = view3DWidth / 2;

    QList<int> sizes = QList<int>() << lastSplitterPosition << (view3DWidth - lastSplitterPosition);
    mSplitter->setSizes(sizes);

  } else {
    // hide scene tree
    lastSplitterPosition = mSceneTree->width();
    QList<int> sizes = QList<int>() << 0 << (lastSplitterPosition + mView3D->width());
    mSplitter->setSizes(sizes);
    updateToggleView3DAction(true);
  }

  updateSceneTreeActions(show);

  setUpdatesEnabled(true);
}

void WbSimulationView::setView3DVisibility(bool visible) {
  static int lastSplitterPosition = -1;
  const int view3DWidth = mView3D->width();

  if (!visible && (view3DWidth > 0)) {
    // hide view 3D
    lastSplitterPosition = view3DWidth;

    QList<int> sizes = QList<int>() << (lastSplitterPosition + mSceneTree->width()) << 0;
    mSplitter->setSizes(sizes);
    updateToggleView3DAction(false);

  } else if (visible && view3DWidth <= 1) {
    // show view 3D
    if (lastSplitterPosition <= 0)
      lastSplitterPosition = mView3D->sizeHint().width();

    const int sceneTreeWidth = mSceneTree->width();
    if (lastSplitterPosition >= sceneTreeWidth)
      lastSplitterPosition = sceneTreeWidth / 2;

    QList<int> sizes = QList<int>() << (sceneTreeWidth - lastSplitterPosition) << lastSplitterPosition;
    mSplitter->setSizes(sizes);
    updateToggleView3DAction(true);
  }
}

void WbSimulationView::updateVisibility() {
  const bool isView3DVisible = mToggleView3DAction->isChecked();
  const bool isSceneTreeVisible = mToggleSceneTreeAction->isChecked();
  const bool isSimulationViewVisible = isView3DVisible || isSceneTreeVisible;

  if (isSimulationViewVisible) {
    setView3DVisibility(isView3DVisible);
    if (isSceneTreeVisible != isSceneTreeButtonStatusVisible())
      toggleSceneTreeVisibility();
  }

  const bool show = isSimulationViewVisible && !isVisible();
  QSize tempMinimumSize;
  if (show) {
    // hack to restore simulation view size
    tempMinimumSize = minimumSize();
    setMinimumSize(mLastSize);
  }

  setVisible(isSimulationViewVisible);

  if (show)
    // restore minimum size
    setMinimumSize(tempMinimumSize);
}

void WbSimulationView::unmuteSound() {
  if (!WbSoundEngine::openAL()) {
    WbLog::warning("no audio device found.");
    return;
  }
  WbPreferences::instance()->setValue("Sound/mute", false);
  const WbSimulationState::Mode mode = WbSimulationState::instance()->mode();
  if (mode != WbSimulationState::FAST && WbSimulationState::instance()->isRendering())
    WbSoundEngine::setMute(false);
  mSoundVolumeSlider->setSliderPosition(WbPreferences::instance()->value("Sound/volume", 80).toInt());
  connect(mSoundVolumeSlider, &QSlider::valueChanged, this, &WbSimulationView::updateSoundVolume);
  updateSoundButtons();
}

void WbSimulationView::muteSound() {
  WbPreferences::instance()->setValue("Sound/mute", true);
  disconnect(mSoundVolumeSlider, &QSlider::valueChanged, this, &WbSimulationView::updateSoundVolume);
  mSoundVolumeSlider->setSliderPosition(0);
  WbSoundEngine::setMute(true);
  updateSoundButtons();
}

void WbSimulationView::updateSoundVolume(int volume) {
  WbSoundEngine::setVolume(volume);
  WbPreferences::instance()->setValue("Sound/volume", volume);
}

void WbSimulationView::hideInappropriateToolBarItems() {
  foreach (QAction *const action, mToolBarExtensionMenu->actions()) {
    // widgets that aren't de facto menu actions (speedometer and volume slider)
    // have blank action text and aren't parented by the toolbar. We need to check
    // the parent as menu separators have blank text but are always parented by the
    // QToolBar instance
    if (action->text().isEmpty() && qobject_cast<QWidget *>(action->parent()) != mToolBar)
      action->setVisible(false);
  }
}

void WbSimulationView::toggleMovieAction(bool isRecording) {
  if (isRecording) {
    mMovieAction->setText(tr("Stop &Movie..."));
    mMovieAction->setStatusTip(tr("Stop video recording."));
    mMovieAction->setIcon(QIcon("enabledIcons:movie_red_button.png"));
    disconnect(mMovieAction, &QAction::triggered, this, &WbSimulationView::makeMovie);
    connect(mMovieAction, &QAction::triggered, this, &WbSimulationView::stopMovie);
  } else {
    mMovieAction->setText(tr("Make &Movie..."));
    mMovieAction->setStatusTip(tr("Start video recording of the current simulation."));
    mMovieAction->setIcon(QIcon("enabledIcons:movie_black_button.png"));
    disconnect(mMovieAction, &QAction::triggered, this, &WbSimulationView::stopMovie);
    connect(mMovieAction, &QAction::triggered, this, &WbSimulationView::makeMovie);
  }

  mMovieAction->setToolTip(mMovieAction->statusTip());
  if (WbFluentStyle::isEnabled())
    updateCaptureAction(isRecording);
}

void WbSimulationView::toggleRecordingIcon() {
  static bool isRecOn = false;

  if (!isRecOn) {
    mMovieAction->setIcon(QIcon("enabledIcons:movie_red_button.png"));
    isRecOn = true;
  } else {
    mMovieAction->setIcon(QIcon("enabledIcons:movie_black_button.png"));
    isRecOn = false;
  }
}

void WbSimulationView::startVideoCapture(const QString &fileName, int codec, int width, int height, int quality,
                                         int acceleration, bool showCaption) {
  WbVideoRecorder *videoRecorder = WbVideoRecorder::instance();
  const bool success = videoRecorder->initRecording(this, WbWorld::instance()->worldInfo()->basicTimeStep(),
                                                    QSize(width, height), quality, codec, acceleration, showCaption, fileName);
  if (success) {
    mSupervisorMovieRecordingEnabled = true;
    mRecordingTimer->start(800);
    toggleMovieAction(true);
    mTakeScreenshotAction->setEnabled(false);
    showRenderingIfNecessary();
    WbMainWindow *mainWindow = dynamic_cast<WbMainWindow *>(parentWidget());
    if (mainWindow->isMinimized()) {
      mWasMinimized = true;
      mainWindow->showMaximized();
    }
  }
}

void WbSimulationView::stopVideoCapture(bool canceled) {
  WbVideoRecorder::instance()->stopRecording(canceled);
  restoreNoRenderingIfNecessary();
  if (mWasMinimized) {
    WbMainWindow *mainWindow = dynamic_cast<WbMainWindow *>(parentWidget());
    mainWindow->showMinimized();
    mWasMinimized = false;
  }
  // re-enable take screenshot action
  mTakeScreenshotAction->setEnabled(true);
  mRecordingTimer->stop();
  toggleMovieAction(false);
  mSupervisorMovieRecordingEnabled = false;
}

void WbSimulationView::cancelSupervisorMovieRecording() {
  if (mSupervisorMovieRecordingEnabled) {
    mView3D->resetScreenshotRequest();
    stopVideoCapture(true);
  }
}

void WbSimulationView::stopMovie() {
  stopVideoCapture();
  WbMainWindow *mainWindow = dynamic_cast<WbMainWindow *>(parentWidget());
  mainWindow->restorePerspective(false, false, true);
}

void WbSimulationView::makeMovie() {
  if (!WbSimulationState::instance()->isRendering()) {
    WbLog::warning(tr("Impossible to record a movie while rendering is turned off."), true);
    return;
  }

  // pause simulation before recording video
  WbSimulationState::Mode currentMode = WbSimulationState::instance()->mode();
  if (!WbSimulationState::instance()->isPaused())
    pause();

  // store our perspective for when we stop
  WbMainWindow *mainWindow = dynamic_cast<WbMainWindow *>(parentWidget());
  mainWindow->savePerspective(false, false);

  WbVideoRecorder *videoRecorder = WbVideoRecorder::instance();
  bool success = videoRecorder->initRecording(this, WbWorld::instance()->worldInfo()->basicTimeStep());
  if (success) {
    mRecordingTimer->start(800);
    toggleMovieAction(true);
    // disable take screenshot action
    mTakeScreenshotAction->setEnabled(false);
  }

  // reset current simulation mode
  WbSimulationState::instance()->setMode(currentMode);
  updateBlackRenderingOverlay();
}

void WbSimulationView::showRenderingIfNecessary() {
  // remove "No Rendering" overlay if necessary
  if (!WbSimulationState::instance()->isRendering()) {
    WbSimulationState::instance()->setRendering(true);
    mView3D->hideBlackRenderingOverlay();
    mNeedToRestoreBlackRenderingOverlay = true;
  }
}

void WbSimulationView::restoreNoRenderingIfNecessary() {
  if (mNeedToRestoreBlackRenderingOverlay) {
    mView3D->showBlackRenderingOverlay();
    WbSimulationState::instance()->setRendering(false);
    mNeedToRestoreBlackRenderingOverlay = false;
  }
}

void WbSimulationView::writeScreenshot() {
  const QImage &image = mView3D->grabWindowBufferNow();
  disconnect(mView3D, &WbView3D::screenshotReady, this, &WbSimulationView::writeScreenshot);

  while (!mScreenshotFileNameList.isEmpty() && !mScreenshotQualityList.isEmpty()) {
    const QString filename = mScreenshotFileNameList.takeFirst();
    if (!image.save(filename, 0, mScreenshotQualityList.takeFirst()))
      WbLog::error(QString("Error while writing file: %1").arg(filename));
    else if (mIsScreenshotRequestedFromGui && mIsDecorationVisible)
      emit requestOpenUrl(filename, tr("The screenshot has been created:\n%1\n\nDo you want to open it now?").arg(filename),
                          tr("Take Screenshot"));
  }

  if (mIsScreenshotRequestedFromGui) {
    WbSimulationState::instance()->resumeSimulation();
    mIsScreenshotRequestedFromGui = false;
  }
  restoreNoRenderingIfNecessary();

  if (mWasMinimized) {
    WbMainWindow *mainWindow = dynamic_cast<WbMainWindow *>(parentWidget());
    mainWindow->showMinimized();
    mWasMinimized = false;
  }

  emit screenshotWritten();
}

void WbSimulationView::takeScreenshotAndSaveAs(const QString &fileName, int quality) {
  mScreenshotQualityList.append(quality);
  mScreenshotFileNameList.append(fileName);
  WbMainWindow *mainWindow = dynamic_cast<WbMainWindow *>(parentWidget());
  if (mainWindow->isMinimized()) {
    mWasMinimized = true;
    mainWindow->showMaximized();
  }
  // In fullscreen mode we don't have a handy dialog to delay things for us so
  // we must ensure the OpenGL context is correct, delaying the screenshot like
  // we do for movies. We can only ask for a screenshot if the view3D is definitely
  // ready.
  if (WbSimulationState::instance()->isPaused() && mIsDecorationVisible) {
    writeScreenshot();
    return;
  }
  connect(mView3D, &WbView3D::screenshotReady, this, &WbSimulationView::writeScreenshot);
  showRenderingIfNecessary();
  mView3D->requestScreenshot();
  mView3D->refresh();

  if (mIsScreenshotRequestedFromGui) {
    WbSimulationState::instance()->resumeSimulation();
    repaintView3D();
  }
}

void WbSimulationView::takeScreenshot() {
  WbSimulationState *simulationState = WbSimulationState::instance();
  simulationState->pauseSimulation();

  static QString otherFilters = tr("Images (*.png *.jpg *.jpeg)");
  static QString dialogCaption = tr("Save as...");

  QFileInfo fi(WbWorld::instance()->fileName());
  QString worldBaseName = fi.baseName();

  QString fileName;
  for (int i = 0; i < 1000; ++i) {
    QString suffix = i == 0 ? "" : QString("_%1").arg(i);
    fileName = WbPreferences::instance()->value("Directories/screenshots").toString() + worldBaseName + suffix + ".png";
    if (!QFileInfo::exists(fileName))
      break;
  }

  // show "save as" dialog when not in full-screen mode
  if (mIsDecorationVisible)
    fileName = QFileDialog::getSaveFileName(this, dialogCaption, WbProject::computeBestPathForSaveAs(fileName), otherFilters);

  if (fileName.isEmpty()) {
    simulationState->resumeSimulation();
    return;
  }

  WbPreferences::instance()->setValue("Directories/screenshots", QFileInfo(fileName).absolutePath() + "/");

  QFileInfo file(fileName);
  QString suffix = file.suffix();
  if (suffix.toLower() == "png" || suffix.toLower() == "jpg" || suffix.toLower() == "jpeg") {
    mIsScreenshotRequestedFromGui = true;
    takeScreenshotAndSaveAs(fileName);
    return;
  }

  if (suffix.isEmpty())
    WbMessageBox::warning(tr("Unable to save screenshot because the file format is missing. "
                             "Please use the '.png', '.jpg' or '.jpeg' file extension to set the file format.")
                            .arg(suffix),
                          this, tr("Missing file format"));
  else
    WbMessageBox::warning(tr("Unable to save screenshot because the '.%1' format is unsupported. "
                             "Please use only the '.png', '.jpg' or '.jpeg' file extension.")
                            .arg(suffix),
                          this, tr("Unsupported file format"));

  simulationState->resumeSimulation();
}

void WbSimulationView::takeThumbnail(const QString &fileName) {
  if (!WbPreferences::instance()->value("General/thumbnail").toBool()) {
    emit thumbnailTaken();
    return;
  }

  mThumbnailFileName = fileName;
  mSizeBeforeThumbnail.setWidth(mView3DContainer->width());
  mSizeBeforeThumbnail.setHeight(mView3DContainer->height());

  mView3D->disableOptionalRenderingAndOverLays();

  const QSize thumnailSize(768, 432);
  enableView3DFixedSize(thumnailSize);
  connect(mView3D, &WbView3D::resized, this, &WbSimulationView::takeScreesnhotForThumbnail);
}

void WbSimulationView::takeScreesnhotForThumbnail() {
  disconnect(mView3D, &WbView3D::resized, this, &WbSimulationView::takeScreesnhotForThumbnail);
  connect(mView3D, &WbView3D::screenshotReady, this, &WbSimulationView::writeScreenshotForThumbnail);
  mView3D->requestScreenshot();
}

void WbSimulationView::writeScreenshotForThumbnail() {
  disconnect(mView3D, &WbView3D::screenshotReady, this, &WbSimulationView::writeScreenshotForThumbnail);
  connect(this, &WbSimulationView::screenshotWritten, this, &WbSimulationView::restoreViewAfterThumbnail);
  takeScreenshotAndSaveAs(mThumbnailFileName);
}

void WbSimulationView::restoreViewAfterThumbnail() {
  disconnect(this, &WbSimulationView::screenshotWritten, this, &WbSimulationView::restoreViewAfterThumbnail);
  mView3D->restoreOptionalRenderingAndOverLays();
  enableView3DFixedSize(mSizeBeforeThumbnail);
  disableView3DFixedSize();
  emit thumbnailTaken();
}

void WbSimulationView::pause() {
  repaintView3D();  // update 3D view if not refreshed after last step
  WbSimulationState::instance()->setMode(WbSimulationState::PAUSE);
}

void WbSimulationView::step() {
  WbSimulationState::instance()->setMode(WbSimulationState::STEP);
  WbSimulationWorld::instance()->step();
  WbSimulationState::instance()->setMode(WbSimulationState::PAUSE);
}

void WbSimulationView::realTime() {
  WbSimulationState::instance()->setMode(WbSimulationState::REALTIME);
}

void WbSimulationView::fast() {
  WbSimulationState::instance()->setMode(WbSimulationState::FAST);
}

void WbSimulationView::disableRendering(bool disabled) {
  if (disabled) {
    mNeedToRestoreRendering = WbSimulationState::instance()->isRendering();
    WbSimulationState::instance()->setRendering(false);
  } else if (mNeedToRestoreRendering) {
    mNeedToRestoreRendering = false;
    WbSimulationState::instance()->setRendering(true);
  }

  WbActionManager::instance()->action(WbAction::RENDERING)->setEnabled(!disabled);
  mView3D->setUserInteractionDisabled(WbAction::DISABLE_RENDERING, disabled);
}

void WbSimulationView::toggleRendering() {
  WbSimulationState::instance()->setRendering(!WbSimulationState::instance()->isRendering());
}

void WbSimulationView::updateBlackRenderingOverlay() {
  if (WbSimulationState::instance()->isRendering())
    retrieveSimulationView();
  else
    renderABlackScreen();
}

void WbSimulationView::prepareWorldLoading() {
  mSceneTree->prepareWorldLoading();
  mView3D->prepareWorldLoading();

  disconnect(mSceneTree, &WbSceneTree::valueChangedFromGui, mView3D, &WbView3D::renderLater);

  // solid selection
  disconnect(mSelection, &WbSelection::visibleHandlesChanged, mView3D, &WbView3D::renderLater);
  disconnect(mSelection, &WbSelection::selectionChangedFromSceneTree, mView3D, &WbView3D::renderLater);
  disconnect(mSelection, &WbSelection::selectionChangedFromView3D, mSceneTree, &WbSceneTree::selectPose);
  disconnect(mSelection, &WbSelection::selectionConfirmedFromView3D, mSceneTree, &WbSceneTree::selectPose);
  disconnect(mSceneTree, &WbSceneTree::nodeSelected, mSelection, &WbSelection::selectNodeFromSceneTree);
}

void WbSimulationView::setWorld(WbSimulationWorld *w) {
  // first set world in mView3D and then in mSceneTree
  // otherwise mView3D receives a selection changed signal from mSceneTree when no
  // world is load and the selection in the two views will mismatch
  mView3D->setWorld(w);
  mSceneTree->setWorld(w);
  updateTitleBarTitle();
  connect(w->worldInfo(), &WbWorldInfo::titleChanged, this, &WbSimulationView::updateTitleBarTitle);
  connect(w, &WbSimulationWorld::physicsStepEnded, WbSelection::instance(),
          &WbSelection::propagateBoundingObjectMaterialUpdate);
  WbControlledWorld *cw = dynamic_cast<WbControlledWorld *>(w);
  assert(cw);
  connect(cw, &WbControlledWorld::stepBlocked, this, &WbSimulationView::disableStepButton);

  // update save action based on simulation world state
  WbActionManager::instance()->setEnabled(WbAction::SAVE_WORLD, false);
  connect(w, &WbWorld::modificationChanged, WbActionManager::instance()->action(WbAction::SAVE_WORLD), &QAction::setEnabled);
  connect(w, &WbSimulationWorld::simulationStartedAfterSave, WbActionManager::instance()->action(WbAction::SAVE_WORLD),
          &QAction::setEnabled);

  connect(mSceneTree, &WbSceneTree::valueChangedFromGui, mView3D, &WbView3D::renderLater);

  // solid selection
  connect(mSelection, &WbSelection::visibleHandlesChanged, mView3D, &WbView3D::renderLater);
  connect(mSelection, &WbSelection::selectionChangedFromSceneTree, mView3D, &WbView3D::renderLater);
  connect(mSelection, &WbSelection::selectionChangedFromView3D, mSceneTree, &WbSceneTree::selectPose);
  connect(mSelection, &WbSelection::selectionConfirmedFromView3D, mSceneTree, &WbSceneTree::selectPose);
  connect(mSceneTree, &WbSceneTree::nodeSelected, mSelection, &WbSelection::selectNodeFromSceneTree);

  WbActionManager *const actionManager = WbActionManager::instance();
  WbViewpoint *const viewpoint = WbSimulationWorld::instance()->viewpoint();
  connect(actionManager->action(WbAction::SOUTH_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::southView);
  connect(actionManager->action(WbAction::NORTH_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::northView);
  connect(actionManager->action(WbAction::EAST_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::eastView);
  connect(actionManager->action(WbAction::WEST_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::westView);
  connect(actionManager->action(WbAction::TOP_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::topView);
  connect(actionManager->action(WbAction::BOTTOM_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::bottomView);
  connect(actionManager->action(WbAction::OBJECT_FRONT_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::objectFrontView);
  connect(actionManager->action(WbAction::OBJECT_BACK_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::objectBackView);
  connect(actionManager->action(WbAction::OBJECT_LEFT_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::objectLeftView);
  connect(actionManager->action(WbAction::OBJECT_RIGHT_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::objectRightView);
  connect(actionManager->action(WbAction::OBJECT_TOP_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::objectTopView);
  connect(actionManager->action(WbAction::OBJECT_BOTTOM_VIEW), &QAction::triggered, viewpoint, &WbViewpoint::objectBottomView);

  connect(WbVideoRecorder::instance(), &WbVideoRecorder::videoCreationStatusChanged, w, &WbWorld::updateVideoRecordingStatus);
  w->updateVideoRecordingStatus(WbVideoRecorder::instance()->isRecording() ? WB_SUPERVISOR_MOVIE_RECORDING :
                                                                             WB_SUPERVISOR_MOVIE_READY);

  mSceneTree->updateSelection();
  disableStepButton(false);
}

// update title bar's title
void WbSimulationView::updateTitleBarTitle() {
  WbWorld *world = WbSimulationWorld::instance();
  const QString &title = world->worldInfo()->title();
  if (title.isEmpty())
    mTitleBar->setTitle(tr("Simulation View"));
  else
    mTitleBar->setTitle(title);
}

void WbSimulationView::repaintView3D() {
  mView3D->renderLater();
}

void WbSimulationView::renderABlackScreen() {
  if (mView3D)
    mView3D->showBlackRenderingOverlay();
}

void WbSimulationView::retrieveSimulationView() {
  if (mView3D)
    mView3D->hideBlackRenderingOverlay();
}

void WbSimulationView::modeKeyPressed(QKeyEvent *event) {
  switch (event->key()) {
    case Qt::Key_0:
      // Ctrl + 0
      pause();
      return;
    case Qt::Key_1:
      // Ctrl + 1
      step();
      return;
    case Qt::Key_2:
      // Ctrl + 2
      realTime();
      return;
    case Qt::Key_3:
      // Ctrl + 3
      fast();
      return;
    case Qt::Key_4:
      // Ctrl + 4
      toggleRendering();
      return;
    default:
      break;
  }
}

void WbSimulationView::disableStepButton(bool disabled) {
  WbActionManager::instance()->action(WbAction::STEP)->setEnabled(!disabled);
}

void WbSimulationView::updatePlayButtons() {
  if (WbFluentStyle::isEnabled()) {
    updateFluentPlayButtons();
    return;
  }

  mToolBar->setUpdatesEnabled(false);

  WbActionManager *manager = WbActionManager::instance();

  QAction *pauseMode = manager->action(WbAction::PAUSE);
  QAction *realtimeMode = manager->action(WbAction::REAL_TIME);
  QAction *fastMode = manager->action(WbAction::FAST);

  mToolBar->removeAction(pauseMode);
  mToolBar->removeAction(realtimeMode);
  mToolBar->removeAction(fastMode);

  QList<QAction *> actions;

  switch (WbSimulationState::instance()->mode()) {
    case WbSimulationState::REALTIME:
      actions << pauseMode << fastMode;
      break;

    case WbSimulationState::FAST:
      actions << realtimeMode << pauseMode;
      break;

    default:  // PAUSE
      actions << realtimeMode << fastMode;
      break;
  }

  mToolBar->insertActions(mPlayAnchor, actions);

  // setObjectName (used by the stylesheet)
  QWidget *pauseWidget = mToolBar->widgetForAction(pauseMode);
  QWidget *realTimeWidget = mToolBar->widgetForAction(realtimeMode);
  QWidget *fastWidget = mToolBar->widgetForAction(fastMode);
  if (fastWidget)
    fastWidget->setObjectName("menuButton");
  if (realTimeWidget)
    realTimeWidget->setObjectName("menuButton");
  if (pauseWidget)
    pauseWidget->setObjectName("menuButton");

  mToolBar->update();

  mToolBar->setUpdatesEnabled(true);
}

void WbSimulationView::updateFluentPlayButtons() {
  // same pair as the classic toolbar; the button that starts or stops the simulation is accented and labelled
  const WbSimulationState::Mode mode = WbSimulationState::instance()->mode();
  QToolButton *accentButton =
    mode == WbSimulationState::REALTIME || mode == WbSimulationState::FAST ? mPauseButton : mRealTimeButton;
  QToolButton *otherButton = mode == WbSimulationState::FAST ? mRealTimeButton : mFastButton;
  const QList<QToolButton *> buttons = {mRealTimeButton, mPauseButton, mFastButton};
  foreach (QToolButton *button, buttons) {
    const bool isAccent = button == accentButton;
    button->setVisible(isAccent || button == otherButton);
    button->setObjectName(isAccent ? "fluentAccentButton" : "menuButton");
    button->setToolButtonStyle(isAccent && !mIsToolBarCompact ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    QIcon icon = button->defaultAction()->icon();
    if (isAccent) {
      const QString name = button == mPauseButton ? "pause_button" : "real_time_button";
      icon = QIcon(QString("enabledIcons:%1_on_accent.png").arg(name));
    }
    button->setIcon(icon);
    button->style()->unpolish(button);
    button->style()->polish(button);
  }
  // the Run and Pause labels don't have the same width
  updateFluentToolBarLabels();
}

void WbSimulationView::updateRendering() {
  WbActionManager::instance()->updateRenderingButton();
  updateBlackRenderingOverlay();
}

void WbSimulationView::updateSoundButtons() {
  mToolBar->setUpdatesEnabled(false);

  WbActionManager *manager = WbActionManager::instance();

  QAction *soundUnmuteAction = manager->action(WbAction::SOUND_UNMUTE);
  QAction *soundMuteAction = manager->action(WbAction::SOUND_MUTE);

  mToolBar->removeAction(soundUnmuteAction);
  mToolBar->removeAction(soundMuteAction);

  bool mute = WbPreferences::instance()->value("Sound/mute", true).toBool();
  mSoundVolumeSlider->setEnabled(!mute);
  mToolBar->insertAction(mSoundAnchor, mute ? soundUnmuteAction : soundMuteAction);

  // setObjectName (used by the stylesheet)
  QWidget *soundEnableWidget = mToolBar->widgetForAction(soundUnmuteAction);
  QWidget *soundDisableWidget = mToolBar->widgetForAction(soundMuteAction);
  if (soundEnableWidget)
    soundEnableWidget->setObjectName("menuButton");
  if (soundDisableWidget)
    soundDisableWidget->setObjectName("menuButton");

  mToolBar->setUpdatesEnabled(true);

  mToolBar->update();
}

QList<QByteArray> WbSimulationView::saveState() const {
  QList<QByteArray> state;
  state << mSplitter->saveState() << mSceneTree->saveState();
  return state;
}

void WbSimulationView::restoreState(QList<QByteArray> state, bool firstLoad) {
  assert(state.size() == 2);

  if (!state[0].isEmpty()) {
    mSplitter->restoreState(state[0]);
    mSplitter->setHandleWidth(mHandleWidth);
  } else if (firstLoad)
    restoreFactoryLayout();

  if (!state[1].isEmpty())
    mSceneTree->restoreState(state[1]);

  updateSceneTreeActions(isVisible() && mSplitter->sizes()[0] > 0);
  updateToggleView3DAction(isVisible() && mView3D->width() > 0);
}

void WbSimulationView::restoreFactoryLayout() {
  const int halfSplitterWidth = mSplitter->width() * 0.5;
  int preferredSceneTreeWidth = mSceneTree->sizeHint().width();
  if (preferredSceneTreeWidth > halfSplitterWidth)
    // default scene tree width should never be bigger than 3D view width
    preferredSceneTreeWidth = halfSplitterWidth;

  QList<int> sizes = QList<int>() << preferredSceneTreeWidth << (mSplitter->width() - preferredSceneTreeWidth);
  mSplitter->setSizes(sizes);
  mSplitter->setHandleWidth(mHandleWidth);
  mSceneTree->restoreFactoryLayout();
  updateSceneTreeActions(isVisible() && mSceneTree->width() > 0);
  updateToggleView3DAction(isVisible() && mView3D->width() > 0);
}

void WbSimulationView::setView3DResizeStretch(bool isSizeFixed) {
  const int view3DStretch = isSizeFixed ? 0 : 1;
  const int emptyCellStretch = isSizeFixed ? 1 : 0;
  mView3DResizeLayout->setColumnStretch(0, view3DStretch);
  mView3DResizeLayout->setColumnStretch(1, emptyCellStretch);
  mView3DResizeLayout->setRowStretch(0, view3DStretch);
  mView3DResizeLayout->setRowStretch(1, emptyCellStretch);
}

void WbSimulationView::enableView3DFixedSize(const QSize &size) {
  setView3DResizeStretch(true);
  mView3DContainer->setMinimumSize(size);
  mView3DContainer->setMaximumSize(size);
  // manually update the WREN render window size
  // on Jenkins machine the resize event is processed too late after the first
  // scene screenshot has already been taken
  mView3D->resizeWren(size.width(), size.height());
}

void WbSimulationView::disableView3DFixedSize() {
  setView3DResizeStretch(false);
  mView3DContainer->setMinimumSize(0, 0);
  mView3DContainer->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
}

void WbSimulationView::applyChanges() {
  mSceneTree->applyChanges();
}

void WbSimulationView::cleanup() {
  mView3D->cleanupEvents();
  mSceneTree->cleanup();
}

void WbSimulationView::internalScreenChangedCallback() {
  mView3D->updateWrenViewportDimensions();
}

WbRobot *WbSimulationView::selectedRobot() const {
  WbBaseNode *selectedNode = mSelection->selectedNode();
  if (selectedNode) {
    WbRobot *robot = dynamic_cast<WbRobot *>(selectedNode);
    // cppcheck-suppress knownConditionTrueFalse
    if (!robot)
      robot = WbNodeUtilities::findRobotAncestor(selectedNode);
    // cppcheck-suppress knownConditionTrueFalse
    if (robot)
      return robot;
  }

  return NULL;
}

void WbSimulationView::keyPressEvent(QKeyEvent *event) {
  mView3D->handleModifierKey(event, true);
}

void WbSimulationView::keyReleaseEvent(QKeyEvent *event) {
  mView3D->handleModifierKey(event, false);
}

void WbSimulationView::hideEvent(QHideEvent *event) {
  // the window-level maximize and scene tree buttons must not act on a hidden view while another dock is maximized
  if (mMaximizeButton) {
    mMaximizeButton->setEnabled(false);
    mShowSceneTreeButton->setEnabled(false);
  }
  mLastSize = size();
  mSplitterStatus = mToggleSceneTreeAction->isChecked() ? SCENE_TREE_VISIBLE : 0;
  mSplitterStatus = mSplitterStatus | (mToggleView3DAction->isChecked() ? VIEW_3D_VISIBLE : 0);
  mToggleSceneTreeAction->blockSignals(true);
  mToggleSceneTreeAction->setChecked(false);
  mToggleSceneTreeAction->blockSignals(false);
  updateToggleView3DAction(false);
}

void WbSimulationView::showEvent(QShowEvent *event) {
  if (mMaximizeButton) {
    mMaximizeButton->setEnabled(true);
    mShowSceneTreeButton->setEnabled(true);
  }
  if (mToggleSceneTreeAction->isChecked() || mToggleView3DAction->isChecked())
    return;

  // show after minimize dock event
  mToggleSceneTreeAction->blockSignals(true);
  mToggleSceneTreeAction->setChecked(mSplitterStatus & SCENE_TREE_VISIBLE);
  mToggleSceneTreeAction->blockSignals(false);
  updateToggleView3DAction(mSplitterStatus & VIEW_3D_VISIBLE);
}

void WbSimulationView::showMenu(const QPoint &position, QWidget *parentWidget) {
  const WbBaseNode *selectedNode = WbSelection::instance() ? WbSelection::instance()->selectedNode() : NULL;
  WbContextMenuGenerator::generateContextMenu(position, selectedNode, parentWidget);
}
