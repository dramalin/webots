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

#ifndef WB_MAIN_WINDOW_HPP
#define WB_MAIN_WINDOW_HPP

//
// Description: Webots main window
//

#include <QtCore/QMap>
#include <QtCore/QPointer>
#include <QtWidgets/QMainWindow>

#include "WbLog.hpp"
#include "WbShareWindow.hpp"

class WbBuildEditor;
class WbConsole;
class WbLinkWindow;
class WbDockWidget;
class WbNode;
class WbOdeDebugger;
class WbRecentFilesList;
class WbRobot;
class WbRobotWindow;
class WbSimulationView;
class WbTcpServer;
#ifdef _WIN32
class WbFluentTitleBar;
#endif

class QDockWidget;
class QMenu;
class QMenuBar;
class QProgressDialog;
class QTimer;

// cppcheck-suppress noConstructor
class WbMainWindow : public QMainWindow {
  Q_OBJECT
  Q_PROPERTY(QString enabledIconPath MEMBER mEnabledIconPath READ enabledIconPath WRITE setEnabledIconPath)
  Q_PROPERTY(QString disabledIconPath MEMBER mDisabledIconPath READ disabledIconPath WRITE setDisabledIconPath)
  Q_PROPERTY(QString coreIconPath MEMBER mCoreIconPath READ coreIconPath WRITE setCoreIconPath)

public:
  explicit WbMainWindow(bool minimizedOnStart, WbTcpServer *tcpServer, QWidget *parent = NULL);
  virtual ~WbMainWindow();

  void lockFullScreen(bool isLocked);
  void savePerspective(bool reloading, bool isSaveEvent = false);
  void restorePerspective(bool reloading, bool firstLoad);

  const QString &enabledIconPath() const { return mEnabledIconPath; }
  const QString &disabledIconPath() const { return mDisabledIconPath; }
  const QString &coreIconPath() const { return mCoreIconPath; }

  void setEnabledIconPath(const QString &path) { mEnabledIconPath = path; }
  void setDisabledIconPath(const QString &path) { mDisabledIconPath = path; }
  void setCoreIconPath(const QString &path) { mCoreIconPath = path; }

  void restorePreferredGeometry(bool minimizedOnStart = false);

  void deleteRobotWindow(WbRobot *robot);

signals:
  void restartRequested();
  void splashScreenCloseRequested();

public slots:
  void loadDifferentWorld(const QString &fileName);
  void loadWorld(const QString &fileName, bool reloading = false);
  bool setFullScreen(bool isEnabled, bool isRecording = false, bool showDialog = true, bool startup = false);
  void showGuidedTour();
  void showUpdatedDialog();
  void setView3DSize(const QSize &size);
  void keepSidePanelsWhileRecording(bool isRecording, const QSize &movieSize = QSize());
  void restoreRenderingDevicesPerspective();
  void resetWorldFromGui();

  QString exportHtmlFiles();
  void setSaveLocally(bool status) { mSaveLocally = status; };
  void uploadScene();
  void startAnimationRecording();

protected:
  bool event(QEvent *event) override;
  void closeEvent(QCloseEvent *event) override;

private slots:
  void updateBeforeWorldLoading(bool reloading);
  void updateAfterWorldLoading(bool reloading, bool firstLoad);
  void newWorld();
  void openWorld();
  void openSampleWorld();
  void saveWorld();
  void saveWorldAs(bool skipSimulationHasRunWarning = false);
  void reloadWorld();
  void resetGui(bool restartControllers);
  void showAboutBox();
  void show3DViewingInfo();
  void show3DMovingInfo();
  void show3DForceInfo();
  void showOpenGlInfo();
  void showUserGuide();
  void showReferenceManual();
  void showAutomobileDocumentation();

  void openGithubRepository();
  void openCyberboticsWebsite();
  void openBugReport();
  void openNewsletterSubscription();
  void openDiscord();
  void openTwitter();
  void openYouTube();
  void openLinkedIn();

  void newProjectDirectory();
  void newRobotController();
  void newPhysicsPlugin();
  void newProto();
  void openPreferencesDialog();
  void openWebotsUpdateDialogFromStartup();
  void openWebotsUpdateDialogFromMenu();
  void restoreLayout();
  void raiseTextEditor();
  void dockConsoleInBottomPanel(WbConsole *console);
  void updateBottomPanelTitleBars();
  void editPhysicsPlugin();
  void simulationEnabledChanged(bool);
  void showStatusBarMessage(WbLog::Level level, const QString &message);
  void editRobotController();
  void showRobotWindow();
  void clearOverlaysMenu();
  void updateOverlayMenu();
  void updateRobotNameInOverlaysMenu();
  void addRobotInOverlaysMenu(WbRobot *robot);
  void removeRobotInOverlaysMenu(const WbRobot *robot);
  void createWorldLoadingProgressDialog();
  void deleteWorldLoadingProgressDialog();
  void setWorldLoadingProgress(const int progress);
  void setWorldLoadingStatus(const QString &status);
  void stopAnimationRecording();
  void toggleAnimationIcon();
  void toggleAnimationAction(bool isRecording);
  void enableAnimationAction();
  void disableAnimationAction();

  void ShareMenu();
  void upload();
  void updateUploadProgressBar(qint64 bytesSent, qint64 bytesTotal);
  void uploadFinished();
  void uploadStatus();

private:
  void showHtmlRobotWindow(WbRobot *robot, bool manualTrigger);
  void closeClientRobotWindow(WbRobot *robot);
  void onSocketOpened();
  bool isInHorizontalDockArea(QDockWidget *dock) const;
  int dockSize(QDockWidget *dock) const;
  QList<WbRobotWindow *> mRobotWindows;
  QList<WbRobot *> mRobotsWaitingForWindowToOpen;
  bool mOnSocketOpen;
  bool mRobotWindowClosed;

  int mExitStatus;
  QList<WbConsole *> mConsoles;
  WbBuildEditor *mTextEditor;
  WbDockWidget *mInspectorDock;
  WbSimulationView *mSimulationView;
  WbRecentFilesList *mRecentFiles;
  WbOdeDebugger *mOdeDebugger;
  QMenu *mRecentFilesSubMenu;
  QByteArray *mFactoryLayout;
  QMenu *mSimulationMenu;
  QMenuBar *mMenuBar;
  QMenu *mOverlayMenu;
  QMenu *mRobotCameraMenu;
  QMenu *mRobotRangeFinderMenu;
  QMenu *mRobotDisplayMenu;
  QAction *mToggleFullScreenAction;
  QAction *mExitFullScreenAction;
  QProgressDialog *mWorldLoadingProgressDialog;
  QProgressDialog *mUploadProgressDialog;
  QTimer *mAnimationRecordingTimer;
  bool mIsFullScreenLocked;
  bool mWorldIsBeingDeleted;

  void createMainTools();
  void createInspectorDock();
  void restoreFactoryDocks();
  void createMenus();

  QMenu *createFileMenu();
  QMenu *createEditMenu();
  QMenu *createViewMenu();
  QMenu *createSimulationMenu();
  QMenu *createBuildMenu();
  QMenu *createOverlayMenu();
  QMenu *createToolsMenu();
  QMenu *createHelpMenu();
  bool proposeToSaveWorld(bool reloading = false);
  QString findHtmlFileName(const char *title);
  void enableToolsWidgetItems(bool enabled);
  void updateWindowTitle();
  void updateSimulationMenu();
  void writePreferences() const;
  void showDocument(const QString &url);
  bool runSimulationHasRunWarningMessage();
  void logActiveControllersTermination();
  void addDock(QWidget *);

  // maximized/minimize dock widgets
  QList<QWidget *> mDockWidgets;
  QWidget *mMaximizedWidget;
  QByteArray mMinimizedDockState;

  // layout saved while a movie forces the 3D view size
  bool mIsLayoutKeptForMovie;
  QList<QPointer<QDockWidget>> mDocksBeforeMovie;
  QList<int> mDockSizesBeforeMovie;
  QByteArray mSplitterStateBeforeMovie;
  int mInspectorMinimumWidthBeforeMovie;
  int mSceneTreeMinimumWidthBeforeMovie;

  // temporarily save devices perspective during PROTO template regeneration
  QHash<QString, QStringList> mTemporaryProtoPerspectives;

  // QSS properties
  QString mEnabledIconPath, mDisabledIconPath, mCoreIconPath;

  WbTcpServer *mTcpServer;
  bool mSaveLocally;

  bool uploadFileExists(const QString &fileName);
  char mUploadType;

  QWidget *createFluentTopArea();

private slots:
  void showOnlineDocumentation(const QString &book, const QString &page = "index");
  void updateProjectPath(const QString &oldPath, const QString &newPath);
  void simulationQuit(int exitStatus);
  void openFileInTextEditor(const QString &fileName, bool modify = true, bool isRobot = false);

  void maximizeDock();
  void minimizeDock();
  void setWidgetMaximized(QWidget *widget, bool maximized);

  void toggleFullScreen(bool enabled);
  void exitFullScreen();

  void openNewConsole(const QString &name = QString("Console"));
  void handleConsoleClosure();

  void openUrl(const QString &fileName, const QString &message, const QString &title);

  void prepareNodeRegeneration(WbNode *node);
  void discardNodeRegeneration() { finalizeNodeRegeneration(NULL); }
  void finalizeNodeRegeneration(WbNode *node);

#ifdef _WIN32
protected:
  void changeEvent(QEvent *event) override;
  // Fluent layout: removes the native caption and gives its behaviour to the Fluent title bar
  bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
  WbFluentTitleBar *mFluentTitleBar;  // NULL unless a Fluent theme is loaded
  void installFluentWindowFrame();
#endif
};

#endif
