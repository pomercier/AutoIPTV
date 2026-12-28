#pragma once
#include "core.h"
#include <QWidget>
#include <QImage>
#include <QProcess>
#include <mpv/client.h>
#include <mpv/render_gl.h>

struct Track { QString type,label; qint64 id=0; bool selected=false; };
class GlSurface;
class Player : public QWidget {
    Q_OBJECT
    friend class GlSurface;
    enum class RecBackend { None, DumpCache, DumpCacheNoSub, FfmpegCopy, DumpCacheTs };
    mpv_handle* mpv=nullptr; mpv_render_context* render=nullptr;
    GlSurface* gl=nullptr;
    QImage frame;
    QTimer poll,startup,rendererDeadline;
    QElapsedTimer continuous,startBudget;
    Channel channel;
    QString effectiveUrl;
    bool active=false,started=false,failed=false,healthReported=false,software=false,loading=false,loaded=false,firstFrame=false,startSeen=false;
    bool testAudio=false,forceSoftware=false,muted=false; int volume=100;
    bool timeshiftEnabled=true;
    bool userPaused=false,timeshiftEngaged=false,baselineCaptured=false,hasSeekableRange=false,eofCached=false;
    double baselineBufferSec=0.0,pauseStartDelaySec=0.0,liveDelaySec=0.0,bufferedAheadSec=0.0,seekableStartSec=0.0,seekableEndSec=0.0;
    QElapsedTimer pauseElapsed,stateEmitTimer,cacheStateTimer;
    bool recording=false;
    RecBackend recBackend=RecBackend::None;
    uint64_t recReplyId=0,recActiveId=0;
    QString recPath;
    QByteArray savedSid;
    bool sidOverridden=false;
    QProcess* ffRec=nullptr;
    QElapsedTimer recTimer;
    int64_t entry=-1;
    int generation=0;
    QString engineError;
    void fail(const QString&,bool streamFailure=true);
    void startLoad();
    void prepareRenderer();
    void fallback(const QString&);
    void initializeGL();
    void paintGL();
    void freeGL();
    void freeRender();
    void renderSoftware();
    bool initializeCore();
    void resetTimeshiftState();
    void refreshCacheMetrics(bool includeRanges=false);
    bool hasIncompatibleSubTrack() const;
    void restoreSubtitleOverride();
    bool startDumpCache(const QString& targetPath,bool disableSubs,RecBackend backend);
    bool startFfmpegRecording(const QString& targetPath);
    void handleRecordingFailure(const QString& reason);
protected:
    void paintEvent(QPaintEvent*) override;
public:
    explicit Player(QWidget* parent=nullptr,bool testAudioOutput=false,bool enableTimeshift=true);
    ~Player() override;
    void open(const Channel&);
    void stop();
    QList<Track> tracks() const;
    void selectTrack(const QString& type,qint64 id);
    void setMuted(bool value);
    void setVolume(int percent);
    QString rendererName() const {return render?(software?"software":"opengl"):"none";}

    // Live pause & delayed playback (timeshift)
    bool isActive() const {return active;}
    bool isLoaded() const {return active&&loaded;}
    bool isPaused() const {return userPaused;}
    bool isTimeshifted() const {return userPaused||timeshiftEngaged||liveDelaySec>=2.0;}
    double liveDelaySeconds() const {return liveDelaySec;}
    double bufferedAheadSeconds() const {return bufferedAheadSec;}
    void setPaused(bool value);
    void togglePause();
    void seekRelative(double seconds);
    void jumpToLive();

    // Lossless Matroska (.mkv) live recording (multi-stage universal backend)
    bool startRecording(const QString& dirPath,const QString& programTitle={},QString* errorOut=nullptr);
    void stopRecording();
    bool isRecording() const {return recording;}
    QString recordingPath() const {return recPath;}
    qint64 recordingElapsedMs() const {return recording&&recTimer.isValid()?recTimer.elapsed():0;}
    qint64 recordingBytes() const;
signals:
    void message(QString);
    void health(Channel,bool success);
    void videoFrame();
    void playbackStateChanged();
    void recordingChanged(bool active,QString filePath,QString statusMessage);
private slots:
    void events();
    void tick();
    void renderRequested();
};
