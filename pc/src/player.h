#pragma once
#include "core.h"
#include <QWidget>
#include <QImage>
#include <mpv/client.h>
#include <mpv/render_gl.h>

struct Track { QString type,label; qint64 id=0; bool selected=false; };
class GlSurface;
class Player : public QWidget {
    Q_OBJECT
    friend class GlSurface;
    mpv_handle* mpv=nullptr; mpv_render_context* render=nullptr;
    GlSurface* gl=nullptr;
    QImage frame;
    QTimer poll,startup,rendererDeadline;
    QElapsedTimer continuous,startBudget;
    Channel channel;
    bool active=false,started=false,failed=false,healthReported=false,software=false,loading=false,loaded=false,firstFrame=false,startSeen=false;
    bool testAudio=false,forceSoftware=false,muted=false; int volume=100;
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
protected:
    void paintEvent(QPaintEvent*) override;
public:
    explicit Player(QWidget* parent=nullptr,bool testAudioOutput=false);
    ~Player() override;
    void open(const Channel&);
    void stop();
    QList<Track> tracks() const;
    void selectTrack(const QString& type,qint64 id);
    void setMuted(bool value);
    void setVolume(int percent);
    QString rendererName() const {return render?(software?"software":"opengl"):"none";}
signals:
    void message(QString);
    void health(Channel,bool success);
    void videoFrame();
private slots:
    void events();
    void tick();
    void renderRequested();
};
