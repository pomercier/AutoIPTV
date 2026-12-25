#pragma once
#include "core.h"
#include "player.h"
#include "i18n.h"
#include <QtWidgets>

constexpr double PX_PER_MIN = 3.0;   // largeur d'une minute dans la grille horaire
constexpr int CH_COL = 218;          // largeur de la colonne des chaînes (fixe à gauche)
constexpr int ROW_H = 62;
constexpr int TOTAL_MIN = 480;       // fenêtre : -2 h … +6 h autour de l'heure courante

class Window : public QMainWindow {
    Q_OBJECT
    QString dbPath; std::unique_ptr<Store> store; QSettings prefs;
    Config config;
    QThread workerThread; Synchronizer* worker=nullptr; bool syncing=false,pendingForce=false;
    QStackedWidget* pages; QWidget *guidePage,*settingsPage,*playerPage;
    QListWidget* list; QWidget* header; QLabel *count,*empty,*status,*message,*osdName,*osdProgram,*osdNext,*osdTimes;
    QLabel* osdLogo; QProgressBar* progress;
    QWidget* osd; Player* player; Player* preview=nullptr; QLabel* previewCaption=nullptr; QWidget* previewHost=nullptr;
    QTimer previewTimer; QString previewChannelId,previewChannelUrl;
    QLineEdit *search,*newM3u,*newEpg; QPushButton *hide,*force,*guideOnly,*clearBtn,*moreM3u,*detWatch,*detFav,*previewMute,*previewDown,*previewUp;
    QComboBox *langBox,*countryBox,*tzBox=nullptr,*appLangBox=nullptr; QLabel *note,*clock,*detHead,*detTitle,*detDesc,*detStatus; QProgressBar* detBar;
    QVBoxLayout *m3uRows,*epgRows; QHBoxLayout* pillLay; QString pillSig;
    QString category,language,country; bool onlyGuide=false,showAllM3u=false; int hx=0,playIndex=-1; qint64 selMid=0;
    QList<Channel> visible,queue; QList<Programs> schedules;
    QNetworkAccessManager logos; QHash<QString,QPixmap> logoCache; QSet<QString> pendingLogos;
    QTimer refreshTimer,syncTimer,osdTimer; QElapsedTimer pressTimer; bool demo=false;
    bool wasFullscreen=false;
    void buildGuide();void buildSettings();void buildPlayer();void refresh();void refreshSettings();void openSettings();void play(int);void zap(int);void leavePlayer();void showOsd();void tracks();void requestSync(bool forceAll=false);void persist();void addUrl(QLineEdit*,QStringList&,bool front);void toggleFavorite(int);void updatePlayer();void updateDetail();void updatePreview();void stopPreview();void setScrollX(int);void scrollNow();void ensureVisible(const Program&);int maxScroll() const;
    QStringList sources() const;
    void syncFinished(const QString&);
    bool eventFilter(QObject*,QEvent*) override;
    void closeEvent(QCloseEvent*) override;
public:
    explicit Window(QString database,bool demoMode=false);
    ~Window() override;
    QPixmap logo(const QString& url);
    void startTestPlayback(){play(0);}
    QList<Channel> const& entries() const {return visible;}
    QList<Programs> const& guide() const {return schedules;}
    qint64 timelineStart() const;
    int scrollX() const {return hx;}
    const Program* selectedProgram(int row) const;
    QString zone() const { return config.timeZone; }
    QString L(const QString& key) const { return trUi(appLang(config.language), key); }
};
