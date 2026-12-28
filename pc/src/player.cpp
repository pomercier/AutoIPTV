#include "player.h"
#include <QOpenGLWidget>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPainter>
#include <QVBoxLayout>
#include <QGuiApplication>
#include <QPointer>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QThread>
#include <clocale>
#include <cstring>

class GlSurface : public QOpenGLWidget {
    Player* owner;
public:
    explicit GlSurface(Player* p):QOpenGLWidget(p),owner(p){setFocusPolicy(Qt::NoFocus);}
    void initializeGL() override {
        connect(context(),&QOpenGLContext::aboutToBeDestroyed,this,[this]{makeCurrent();owner->freeGL();doneCurrent();},Qt::DirectConnection);
        owner->initializeGL();
    }
    void paintGL() override {owner->paintGL();}
};
static void wake(void* ctx){QMetaObject::invokeMethod(static_cast<Player*>(ctx),"events",Qt::QueuedConnection);}
static void redraw(void* ctx){QMetaObject::invokeMethod(static_cast<Player*>(ctx),"renderRequested",Qt::QueuedConnection);}
static void* resolve(void*,const char* name){auto ctx=QOpenGLContext::currentContext();return ctx?reinterpret_cast<void*>(ctx->getProcAddress(QByteArray(name))):nullptr;}
Player::Player(QWidget* parent,bool testAudioOutput,bool enableTimeshift)
    :QWidget(parent),testAudio(testAudioOutput),timeshiftEnabled(enableTimeshift){
    setFocusPolicy(Qt::StrongFocus);setAttribute(Qt::WA_OpaquePaintEvent);
    auto l=new QVBoxLayout(this);l->setContentsMargins(0,0,0,0);
    forceSoftware=qEnvironmentVariable("AUTOIPTV_RENDERER").compare("software",Qt::CaseInsensitive)==0||QGuiApplication::platformName()=="offscreen"||QGuiApplication::platformName()=="minimal";
    poll.setInterval(100);connect(&poll,&QTimer::timeout,this,&Player::tick);
    startup.setSingleShot(true);startup.setInterval(8000);connect(&startup,&QTimer::timeout,this,[this]{
        if(!active||started)return;
        if(loaded&&!firstFrame)fail("Lecteur — aucune image reçue en 8 s",false);
        else fail("Flux indisponible — délai de 8 s");
    });
    rendererDeadline.setSingleShot(true);rendererDeadline.setInterval(1000);connect(&rendererDeadline,&QTimer::timeout,this,[this]{if(active&&!render)fallback("OpenGL indisponible (délai d'initialisation)");});
}
bool Player::initializeCore(){
    if(mpv)return true;
    // Defensive guard for embedded use and locale changes after QApplication.
    // libmpv explicitly refuses non-C LC_NUMERIC (e.g. fr_CA decimal comma).
    const char* numericLocale=std::setlocale(LC_NUMERIC,nullptr);
    if(!numericLocale||std::strcmp(numericLocale,"C")!=0){
        if(!std::setlocale(LC_NUMERIC,"C")){engineError="LC_NUMERIC : impossible de sélectionner C";return false;}
        qInfo()<<"AutoIPTV : LC_NUMERIC normalisé pour libmpv";
    }
    mpv=mpv_create();if(!mpv){engineError="mpv_create malgré LC_NUMERIC=C (vérifier mémoire/libmpv)";return false;}
    auto opt=[&](const char* name,const char* value,bool mandatory=false){auto r=mpv_set_option_string(mpv,name,value);if(r<0){qWarning()<<"AutoIPTV option MPV"<<name<<mpv_error_string(r);if(mandatory)engineError=QString("%1 : %2").arg(name,mpv_error_string(r));}return r>=0||!mandatory;};
    bool ok=opt("config","no",true)&&opt("vo","libmpv",true)&&opt("idle","yes",true);
    opt("hwdec","auto-safe");opt("terminal","no");opt("input-default-bindings","no");
    opt("network-timeout","8");opt("cache","yes");opt("hls-bitrate","max");
    if(timeshiftEnabled){
        const QString cacheDir=defaultTimeshiftDir();
        QDir().mkpath(cacheDir);
        opt("cache-on-disk","yes");
        opt("demuxer-cache-dir",cacheDir.toUtf8().constData());
        opt("demuxer-cache-unlink-files","immediate");
        opt("demuxer-seekable-cache","yes");
        opt("force-seekable","yes");
        opt("demuxer-max-bytes","512MiB");
        opt("demuxer-max-back-bytes","128MiB");
        opt("demuxer-readahead-secs","86400");
        opt("cache-secs","86400");
        opt("cache-pause","yes");
        opt("cache-pause-wait","1");
    }else{
        opt("demuxer-max-bytes","64MiB");
        opt("demuxer-max-back-bytes","16MiB");
    }
    if(testAudio)opt("ao","null",true);
    int ret=ok?mpv_initialize(mpv):MPV_ERROR_OPTION_ERROR;
    if(ret<0){if(engineError.isEmpty())engineError=QString::fromUtf8(mpv_error_string(ret));mpv_destroy(mpv);mpv=nullptr;return false;}
    if(muted)mpv_set_property_string(mpv,"mute","yes");
    if(volume!=100)mpv_set_property_string(mpv,"volume",QByteArray::number(volume).constData());
    mpv_set_wakeup_callback(mpv,wake,this);return true;
}
Player::~Player(){
    stop();if(mpv)mpv_set_wakeup_callback(mpv,nullptr,nullptr);
    if(gl){if(gl->context())QObject::disconnect(gl->context(),nullptr,gl,nullptr);if(render&&!software&&gl->isValid()){gl->makeCurrent();freeRender();gl->doneCurrent();}delete gl;gl=nullptr;}
    if(render)freeRender();if(mpv){mpv_terminate_destroy(mpv);mpv=nullptr;}
}
void Player::resetTimeshiftState(){
    userPaused=false;timeshiftEngaged=false;baselineCaptured=false;hasSeekableRange=false;eofCached=false;
    baselineBufferSec=0.0;pauseStartDelaySec=0.0;liveDelaySec=0.0;bufferedAheadSec=0.0;seekableStartSec=0.0;seekableEndSec=0.0;
    pauseElapsed.invalidate();stateEmitTimer.invalidate();cacheStateTimer.invalidate();
}
void Player::freeRender(){if(render){mpv_render_context_set_update_callback(render,nullptr,nullptr);mpv_render_context_free(render);render=nullptr;}}
void Player::freeGL(){
    if(!software&&render){freeRender();if(active)QTimer::singleShot(0,this,[this]{if(active&&!render)fallback("Contexte OpenGL perdu");});}
}
void Player::initializeGL(){
    if(!mpv||software||render)return;
    mpv_opengl_init_params init{resolve,nullptr};mpv_render_param p[]={{MPV_RENDER_PARAM_API_TYPE,const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},{MPV_RENDER_PARAM_OPENGL_INIT_PARAMS,&init},{MPV_RENDER_PARAM_INVALID,nullptr}};
    int ret=mpv_render_context_create(&render,mpv,p);
    if(ret<0){render=nullptr;QTimer::singleShot(0,this,[this,ret]{if(active&&!render)fallback(QString("OpenGL : %1").arg(mpv_error_string(ret)));});return;}
    qInfo()<<"AutoIPTV rendu OpenGL initialisé";rendererDeadline.stop();mpv_render_context_set_update_callback(render,redraw,this);
    if(active)QTimer::singleShot(0,this,[this]{startLoad();});
}
void Player::paintGL(){
    if(!gl)return;
    if(!render||software){if(auto ctx=QOpenGLContext::currentContext()){ctx->functions()->glClearColor(0,0,0,1);ctx->functions()->glClear(GL_COLOR_BUFFER_BIT);}return;}
    auto flags=mpv_render_context_update(render);mpv_opengl_fbo fbo{int(gl->defaultFramebufferObject()),int(gl->width()*gl->devicePixelRatioF()),int(gl->height()*gl->devicePixelRatioF()),0};int flip=1,block=0;
    mpv_render_param p[]={{MPV_RENDER_PARAM_OPENGL_FBO,&fbo},{MPV_RENDER_PARAM_FLIP_Y,&flip},{MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME,&block},{MPV_RENDER_PARAM_INVALID,nullptr}};
    int ret=mpv_render_context_render(render,p);
    if(ret>=0&&(flags&MPV_RENDER_UPDATE_FRAME)&&active&&loaded){firstFrame=true;emit videoFrame();}
    if(ret<0&&active)QTimer::singleShot(0,this,[this]{if(active&&!software)fallback("Échec du rendu OpenGL");});
}
void Player::prepareRenderer(){
    if(render){startLoad();return;}
    if(forceSoftware){fallback("Mode compatible");return;}
    rendererDeadline.start();
    if(!gl){gl=new GlSurface(this);layout()->addWidget(gl);gl->show();}
    else {gl->show();gl->update();if(gl->isValid()){gl->makeCurrent();initializeGL();gl->doneCurrent();}}
}
void Player::fallback(const QString& reason){
    if(!active||(software&&render))return;
    stopRecording();
    rendererDeadline.stop();startup.stop();poll.stop();
    qWarning().noquote()<<"AutoIPTV :"<<reason<<"— bascule vers le rendu compatible";
    // A backend error is not a dead channel. Reset only this playback.
    if(mpv){const char* stopCmd[]={"stop",nullptr};mpv_command(mpv,stopCmd);}
    if(gl){if(render&&gl->isValid()){gl->makeCurrent();freeRender();gl->doneCurrent();}gl->hide();auto old=gl;gl=nullptr;if(old->context())QObject::disconnect(old->context(),nullptr,old,nullptr);old->deleteLater();}
    if(render)freeRender();
    software=true;loading=false;loaded=false;entry=-1;started=false;firstFrame=false;continuous.invalidate();resetTimeshiftState();
    // Copy-back decoders can still use hardware, without requiring OpenGL interop.
    mpv_set_property_string(mpv,"hwdec","auto-copy");
    mpv_set_property_string(mpv,"sw-fast","yes");
    mpv_render_param params[]={{MPV_RENDER_PARAM_API_TYPE,const_cast<char*>(MPV_RENDER_API_TYPE_SW)},{MPV_RENDER_PARAM_INVALID,nullptr}};
    int ret=mpv_render_context_create(&render,mpv,params);
    if(ret<0){render=nullptr;fail(QString("Lecteur MPV — rendu compatible : %1").arg(mpv_error_string(ret)),false);return;}
    qInfo()<<"AutoIPTV rendu logiciel initialisé";mpv_render_context_set_update_callback(render,redraw,this);startLoad();
}
void Player::renderSoftware(){
    if(!software||!render||!active)return;
    const auto flags=mpv_render_context_update(render);
    QSize sz=size();if(sz.isEmpty())return;sz.scale(QSize(1280,720),Qt::KeepAspectRatio);
    if(sz.width()<16||sz.height()<16)return;
    int w=(sz.width()+15)&~15,h=sz.height();
    bool resized=frame.size()!=QSize(w,h);if(resized){frame=QImage(w,h,QImage::Format_RGB32);frame.fill(Qt::black);}
    if(!(flags&MPV_RENDER_UPDATE_FRAME)&&!resized)return;
    int dims[]={w,h};size_t stride=size_t(frame.bytesPerLine());char fmt[]="bgr0";int block=0;
    mpv_render_param params[]={{MPV_RENDER_PARAM_SW_SIZE,dims},{MPV_RENDER_PARAM_SW_FORMAT,fmt},{MPV_RENDER_PARAM_SW_STRIDE,&stride},{MPV_RENDER_PARAM_SW_POINTER,frame.bits()},{MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME,&block},{MPV_RENDER_PARAM_INVALID,nullptr}};
    int ret=mpv_render_context_render(render,params);
    if(ret>=0){if(loaded&&(flags&MPV_RENDER_UPDATE_FRAME)){firstFrame=true;emit videoFrame();}update();}
    else fail(QString("Lecteur MPV — image : %1").arg(mpv_error_string(ret)),false);
}
void Player::paintEvent(QPaintEvent*){QPainter p(this);p.fillRect(rect(),Qt::black);if(software&&active&&!frame.isNull())p.drawImage(rect(),frame);}
void Player::renderRequested(){if(!active)return;if(software)renderSoftware();else if(gl)gl->update();}
void Player::open(const Channel& c){
    // Finalize any active recording cleanly before switching or reloading a channel.
    stopRecording();
    // replace is atomic playlist manipulation; never queue a stop behind a new load.
    active=false;startup.stop();poll.stop();rendererDeadline.stop();continuous.invalidate();resetTimeshiftState();
    channel=c;effectiveUrl=c.url;active=true;started=false;failed=false;healthReported=false;loading=false;loaded=false;firstFrame=false;startSeen=false;entry=-1;
    const int gen=++generation;
    startBudget.start();frame=QImage();update();emit message("Connexion…");emit playbackStateChanged();
    if(!initializeCore()){fail("Lecteur MPV indisponible : "+engineError,false);return;}
    // For main player HTTP/HTTPS streams, resolve multi-variant HLS master playlists
    // to their highest-bandwidth media variant in the background so libmpv has no
    // unprobed ghost variants (which would break Matroska dump-cache recording).
    const QUrl u(c.url.trimmed());
    const QString pathLower=u.path().toLower();
    const bool mayBeHlsMaster=timeshiftEnabled&&u.isValid()&&!u.host().isEmpty()
        &&(u.scheme()==QStringLiteral("http")||u.scheme()==QStringLiteral("https"))
        &&!pathLower.endsWith(QStringLiteral(".ts"))&&!pathLower.endsWith(QStringLiteral(".mp4"))
        &&!pathLower.endsWith(QStringLiteral(".mkv"))&&!pathLower.endsWith(QStringLiteral(".mpd"));
    if(mayBeHlsMaster){
        QPointer<Player> guard(this);
        const QString rawUrl=c.url,agent=c.agent,ref=c.referer;
        QThread* resolver=QThread::create([guard,gen,rawUrl,agent,ref]{
            const QString resolved=resolvePlayableHlsUrl(rawUrl,agent,ref,1500);
            if(!guard)return;
            QMetaObject::invokeMethod(guard,[guard,gen,resolved]{
                if(!guard||!guard->active||guard->generation!=gen)return;
                guard->effectiveUrl=resolved.isEmpty()?guard->channel.url:resolved;
                guard->prepareRenderer();
            },Qt::QueuedConnection);
        });
        connect(resolver,&QThread::finished,resolver,&QObject::deleteLater);
        resolver->start();
        return;
    }
    prepareRenderer();
}
void Player::startLoad(){
    if(!active||!mpv||!render||loading)return;
    loading=true;loaded=false;startSeen=false;entry=-1;
    auto agent=(channel.agent.isEmpty()?"AutoIPTV/1.0":channel.agent).toUtf8(),ref=channel.referer.toUtf8();
    auto url=(effectiveUrl.isEmpty()?channel.url:effectiveUrl).toUtf8();
    mpv_set_property_string(mpv,"user-agent",agent.constData());mpv_set_property_string(mpv,"referrer",ref.constData());mpv_set_property_string(mpv,"pause","no");
    const char* cmd[]={"loadfile",url.constData(),"replace",nullptr};
    int ret=mpv_command(mpv,cmd);if(ret<0){fail(QString("Impossible de lancer le flux (%1)").arg(mpv_error_string(ret)),false);return;}
    mpv_get_property(mpv,"playlist/0/id",MPV_FORMAT_INT64,&entry);
    qInfo()<<"AutoIPTV ouverture flux, rendu"<<rendererName()<<"entrée"<<entry;startup.start(qMax(1,8000-int(startBudget.elapsed())));poll.start();
}
void Player::stop(){
    stopRecording();
    active=false;loading=false;loaded=false;startup.stop();poll.stop();rendererDeadline.stop();continuous.invalidate();resetTimeshiftState();
    if(mpv){const char* cmd[]={"stop",nullptr};mpv_command(mpv,cmd);}
    frame=QImage();update();emit playbackStateChanged();
}
void Player::fail(const QString& err,bool streamFailure){
    if(!active||failed)return;failed=true;qWarning().noquote()<<err;
    if(streamFailure)emit health(channel,false);emit message(err);stop();
}
void Player::events(){
    if(!mpv)return;
    for(;;){auto e=mpv_wait_event(mpv,0);if(e->event_id==MPV_EVENT_NONE)break;
        if(e->event_id==MPV_EVENT_START_FILE&&active){auto f=static_cast<mpv_event_start_file*>(e->data);if(entry<0)entry=f->playlist_entry_id;if(f->playlist_entry_id==entry){startSeen=true;loaded=false;}}
        if(e->event_id==MPV_EVENT_FILE_LOADED&&active&&loading&&startSeen){int64_t id=-1;mpv_get_property(mpv,"playlist/0/id",MPV_FORMAT_INT64,&id);if(id==entry||entry<0){loaded=true;if(entry<0)entry=id;emit playbackStateChanged();}}
        if(e->event_id==MPV_EVENT_COMMAND_REPLY){
            if(e->reply_userdata!=0&&e->reply_userdata==recActiveId){
                if(recording){
                    if(e->error<0){
                        handleRecordingFailure(QString::fromUtf8(mpv_error_string(e->error)));
                    }else{
                        const QString donePath=recPath;
                        recording=false;recBackend=RecBackend::None;recActiveId=0;recTimer.invalidate();
                        restoreSubtitleOverride();
                        const qint64 sz=QFileInfo(donePath).size();
                        emit recordingChanged(false,donePath,sz>0?QString("Enregistrement terminé : %1 (%2)").arg(QFileInfo(donePath).fileName(),formatByteSize(sz)):QString("Enregistrement terminé."));
                        emit playbackStateChanged();
                    }
                }
            }
        }
        if(e->event_id==MPV_EVENT_END_FILE&&active){auto f=static_cast<mpv_event_end_file*>(e->data);qInfo()<<"AutoIPTV fin entrée"<<f->playlist_entry_id<<"courante"<<entry<<"raison"<<f->reason<<"erreur"<<f->error;if(f->playlist_entry_id!=entry)continue;
            if(f->reason==MPV_END_FILE_REASON_ERROR){
                if(f->error==MPV_ERROR_VO_INIT_FAILED&&!software){QTimer::singleShot(0,this,[this,g=generation]{if(active&&g==generation)fallback("Échec de sortie vidéo");});}
                else fail(QString("Flux indisponible (%1)").arg(mpv_error_string(f->error)),f->error!=MPV_ERROR_VO_INIT_FAILED&&f->error!=MPV_ERROR_AO_INIT_FAILED);
            }else if(f->reason==MPV_END_FILE_REASON_EOF){if(started){emit message("Flux terminé");stop();}else fail("Flux terminé avant démarrage");}
        }
    }
}
void Player::refreshCacheMetrics(bool includeRanges){
    if(!mpv||!active||!loaded)return;
    double dur=-1.0,pos=-1.0,cacheEnd=-1.0;
    const bool hasDur=mpv_get_property(mpv,"demuxer-cache-duration",MPV_FORMAT_DOUBLE,&dur)>=0&&dur>=0.0;
    const bool hasPos=mpv_get_property(mpv,"time-pos",MPV_FORMAT_DOUBLE,&pos)>=0;
    const bool hasEnd=mpv_get_property(mpv,"demuxer-cache-time",MPV_FORMAT_DOUBLE,&cacheEnd)>=0;
    if(hasDur)bufferedAheadSec=dur;
    else if(hasPos&&hasEnd&&cacheEnd>=pos)bufferedAheadSec=cacheEnd-pos;
    if(includeRanges||!cacheStateTimer.isValid()||cacheStateTimer.elapsed()>=500){
        cacheStateTimer.restart();
        mpv_node st;
        if(mpv_get_property(mpv,"demuxer-cache-state",MPV_FORMAT_NODE,&st)>=0){
            if(st.format==MPV_FORMAT_NODE_MAP&&st.u.list){
                for(int i=0;i<st.u.list->num;++i){
                    const QByteArray key(st.u.list->keys[i]);
                    const mpv_node& v=st.u.list->values[i];
                    if(key=="eof-cached"&&v.format==MPV_FORMAT_FLAG){eofCached=v.u.flag!=0;}
                    else if(key=="seekable-ranges"&&v.format==MPV_FORMAT_NODE_ARRAY&&v.u.list&&v.u.list->num>0){
                        bool found=false;double minS=0.0,maxE=0.0;
                        for(int r=0;r<v.u.list->num;++r){
                            const mpv_node& item=v.u.list->values[r];
                            if(item.format!=MPV_FORMAT_NODE_MAP||!item.u.list)continue;
                            double rs=0.0,re=0.0;bool hs=false,he=false;
                            for(int k=0;k<item.u.list->num;++k){
                                const QByteArray rk(item.u.list->keys[k]);
                                const mpv_node& rv=item.u.list->values[k];
                                if(rk=="start"&&rv.format==MPV_FORMAT_DOUBLE){rs=rv.u.double_;hs=true;}
                                if(rk=="end"&&rv.format==MPV_FORMAT_DOUBLE){re=rv.u.double_;he=true;}
                            }
                            if(hs&&he){
                                if(!found){minS=rs;maxE=re;found=true;}
                                else{minS=qMin(minS,rs);maxE=qMax(maxE,re);}
                            }
                        }
                        if(found){hasSeekableRange=true;seekableStartSec=minS;seekableEndSec=maxE;}
                    }
                }
            }
            mpv_free_node_contents(&st);
        }
    }
    if(started&&!baselineCaptured&&hasDur){
        baselineBufferSec=qBound(0.0,dur,8.0);
        baselineCaptured=true;
    }
    if(userPaused){
        const double wallDelay=pauseStartDelaySec+(pauseElapsed.isValid()?pauseElapsed.elapsed()/1000.0:0.0);
        const double demuxDelay=(!eofCached)?qMax(0.0,bufferedAheadSec-baselineBufferSec):0.0;
        liveDelaySec=qMax(wallDelay,demuxDelay);
    }else if(timeshiftEngaged){
        if(!eofCached){
            const double demuxDelay=qMax(0.0,bufferedAheadSec-baselineBufferSec);
            liveDelaySec=demuxDelay;
            if(liveDelaySec<0.75)timeshiftEngaged=false;
        }else{
            liveDelaySec=pauseStartDelaySec;
        }
    }else{
        liveDelaySec=0.0;
    }
}
void Player::tick(){
    if(!active||!mpv||!loaded)return;
    int idle=1,pause=1,cache=0;double pos=0;
    bool reading=mpv_get_property(mpv,"core-idle",MPV_FORMAT_FLAG,&idle)>=0&&!idle&&mpv_get_property(mpv,"pause",MPV_FORMAT_FLAG,&pause)>=0&&!pause&&mpv_get_property(mpv,"time-pos",MPV_FORMAT_DOUBLE,&pos)>=0;
    mpv_get_property(mpv,"paused-for-cache",MPV_FORMAT_FLAG,&cache);reading=reading&&!cache;
    // Require actual decoded image for video; audio-only radio can start without one.
    int64_t vid=0;bool hasVideo=mpv_get_property(mpv,"vid",MPV_FORMAT_INT64,&vid)>=0&&vid>0;
    if(!software&&hasVideo&&!firstFrame&&startBudget.elapsed()>=2500){
        fallback("Aucune image OpenGL après chargement");return;
    }
    reading=reading&&(!hasVideo||firstFrame);
    if(reading){if(!started){started=true;startup.stop();emit message({});}
        if(!continuous.isValid())continuous.start();
        if(continuous.elapsed()>=5000&&!healthReported){healthReported=true;char* hw=mpv_get_property_string(mpv,"hwdec-current");qInfo().noquote()<<"AutoIPTV décodage :"<<(hw&&*hw&&QByteArray(hw)!="no"?QString::fromUtf8(hw):QString("logiciel"));if(hw)mpv_free(hw);emit health(channel,true);}
    }else continuous.invalidate();
    if(timeshiftEnabled||recording){
        refreshCacheMetrics(false);
        if((userPaused||timeshiftEngaged||recording)&&(!stateEmitTimer.isValid()||stateEmitTimer.elapsed()>=500)){
            stateEmitTimer.restart();
            emit playbackStateChanged();
        }
    }
}
void Player::setPaused(bool value){
    if(!active||!mpv||!loaded||!timeshiftEnabled)return;
    if(userPaused==value)return;
    refreshCacheMetrics(true);
    if(value){
        userPaused=true;
        timeshiftEngaged=true;
        pauseStartDelaySec=liveDelaySec;
        pauseElapsed.start();
        mpv_set_property_string(mpv,"pause","yes");
    }else{
        const double wallDelay=pauseStartDelaySec+(pauseElapsed.isValid()?pauseElapsed.elapsed()/1000.0:0.0);
        const double demuxDelay=(!eofCached)?qMax(0.0,bufferedAheadSec-baselineBufferSec):0.0;
        pauseStartDelaySec=qMax(wallDelay,demuxDelay);
        liveDelaySec=pauseStartDelaySec;
        userPaused=false;
        pauseElapsed.invalidate();
        mpv_set_property_string(mpv,"pause","no");
    }
    stateEmitTimer.restart();
    emit playbackStateChanged();
}
void Player::togglePause(){setPaused(!userPaused);}
void Player::seekRelative(double seconds){
    if(!active||!mpv||!loaded||!timeshiftEnabled)return;
    refreshCacheMetrics(true);
    double pos=0.0;
    if(mpv_get_property(mpv,"time-pos",MPV_FORMAT_DOUBLE,&pos)<0)return;
    double target=pos+seconds;
    double maxEnd=seekableEndSec;
    if(!hasSeekableRange){
        double cacheTime=0.0;
        if(mpv_get_property(mpv,"demuxer-cache-time",MPV_FORMAT_DOUBLE,&cacheTime)>=0)maxEnd=cacheTime;
        else maxEnd=pos+bufferedAheadSec;
    }
    const double minStart=hasSeekableRange?seekableStartSec:0.0;
    const double safeUpper=qMax(minStart,maxEnd-0.75);
    target=qBound(minStart,target,safeUpper);
    const QByteArray targetStr=QByteArray::number(target,'f',3);
    const char* cmd[]={"seek",targetStr.constData(),"absolute",nullptr};
    if(mpv_command(mpv,cmd)>=0){
        const double newLag=qMax(0.0,(maxEnd-target)-baselineBufferSec);
        liveDelaySec=newLag;
        pauseStartDelaySec=newLag;
        timeshiftEngaged=userPaused||newLag>=1.5;
        if(userPaused)pauseElapsed.restart();
        stateEmitTimer.restart();
        emit playbackStateChanged();
    }
}
void Player::jumpToLive(){
    if(!active||!mpv||!loaded||!timeshiftEnabled)return;
    refreshCacheMetrics(true);
    double liveEdge=seekableEndSec;
    if(!hasSeekableRange){
        double cacheTime=0.0;
        if(mpv_get_property(mpv,"demuxer-cache-time",MPV_FORMAT_DOUBLE,&cacheTime)>=0)liveEdge=cacheTime;
    }
    if(liveEdge>0.0){
        const double target=qMax(0.0,liveEdge-0.5);
        const QByteArray targetStr=QByteArray::number(target,'f',3);
        const char* cmd[]={"seek",targetStr.constData(),"absolute",nullptr};
        mpv_command(mpv,cmd);
    }
    if(userPaused){
        userPaused=false;
        pauseElapsed.invalidate();
        mpv_set_property_string(mpv,"pause","no");
    }
    timeshiftEngaged=false;
    liveDelaySec=0.0;
    pauseStartDelaySec=0.0;
    stateEmitTimer.restart();
    emit playbackStateChanged();
}
bool Player::hasIncompatibleSubTrack() const {
    if(!mpv)return false;
    mpv_node list;
    if(mpv_get_property(mpv,"track-list",MPV_FORMAT_NODE,&list)<0)return false;
    bool incompatible=false;
    if(list.format==MPV_FORMAT_NODE_ARRAY&&list.u.list){
        for(int i=0;i<list.u.list->num;++i){
            const auto& n=list.u.list->values[i];
            if(n.format!=MPV_FORMAT_NODE_MAP||!n.u.list)continue;
            QByteArray type,codec;bool selected=false;
            for(int k=0;k<n.u.list->num;++k){
                const QByteArray key(n.u.list->keys[k]);
                const auto& v=n.u.list->values[k];
                if(key=="type"&&v.format==MPV_FORMAT_STRING)type=QByteArray(v.u.string);
                if(key=="codec"&&v.format==MPV_FORMAT_STRING)codec=QByteArray(v.u.string).toLower();
                if(key=="selected"&&v.format==MPV_FORMAT_FLAG)selected=v.u.flag!=0;
            }
            if(type=="sub"&&selected){
                // Matroska muxer rejects CEA/EIA-608/708 closed captions and teletext streams.
                if(codec.contains("608")||codec.contains("708")||codec.contains("teletext")||codec=="mov_text"||codec=="tx3g"||codec.isEmpty()){
                    incompatible=true;break;
                }
            }
        }
    }
    mpv_free_node_contents(&list);
    return incompatible;
}
void Player::restoreSubtitleOverride(){
    if(!sidOverridden)return;
    sidOverridden=false;
    if(mpv&&!savedSid.isEmpty())mpv_set_property_string(mpv,"sid",savedSid.constData());
    savedSid.clear();
}
bool Player::startDumpCache(const QString& targetPath,bool disableSubs,RecBackend backend){
    if(!mpv)return false;
    if(disableSubs&&!sidOverridden){
        char* cur=mpv_get_property_string(mpv,"sid");
        savedSid=cur?QByteArray(cur):QByteArray("auto");
        if(cur)mpv_free(cur);
        sidOverridden=true;
        mpv_set_property_string(mpv,"sid","no");
    }
    refreshCacheMetrics(true);
    double startPos=0.0;
    if(mpv_get_property(mpv,"time-pos",MPV_FORMAT_DOUBLE,&startPos)<0||startPos<0.0)startPos=0.0;
    if(hasSeekableRange&&seekableEndSec>=seekableStartSec){
        startPos=qBound(seekableStartSec,startPos,seekableEndSec);
    }
    const QByteArray startStr=QByteArray::number(startPos,'f',3);
    const QByteArray pathUtf8=targetPath.toUtf8();
    const uint64_t id=++recReplyId;
    const char* cmd[]={"dump-cache",startStr.constData(),"no",pathUtf8.constData(),nullptr};
    if(mpv_command_async(mpv,id,cmd)<0)return false;
    recBackend=backend;
    recActiveId=id;
    recPath=targetPath;
    return true;
}
bool Player::startFfmpegRecording(const QString& targetPath){
    const QString ffmpegBin=QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if(ffmpegBin.isEmpty())return false;
    const QString srcUrl=effectiveUrl.isEmpty()?channel.url:effectiveUrl;
    if(srcUrl.isEmpty())return false;
    if(ffRec){ffRec->kill();ffRec->deleteLater();ffRec=nullptr;}
    ffRec=new QProcess(this);
    QStringList args{"-hide_banner","-loglevel","error","-y"};
    const QUrl u(srcUrl);
    if(u.scheme()==QStringLiteral("http")||u.scheme()==QStringLiteral("https")){
        const QString ua=channel.agent.isEmpty()?QStringLiteral("AutoIPTV/1.0"):channel.agent;
        args<<"-user_agent"<<ua;
        if(!channel.referer.isEmpty())args<<"-headers"<<(QStringLiteral("Referer: ")+channel.referer+QStringLiteral("\r\n"));
        args<<"-reconnect"<<"1"<<"-reconnect_streamed"<<"1"<<"-reconnect_delay_max"<<"5";
    }
    args<<"-i"<<srcUrl
        <<"-sn"<<"-dn"
        <<"-c"<<"copy"<<"-f"<<"matroska"<<targetPath;
    QPointer<QProcess> proc(ffRec);
    connect(ffRec,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this,proc](int exitCode,QProcess::ExitStatus){
        if(proc!=ffRec)return;
        const QString errOut=QString::fromUtf8(ffRec->readAllStandardError()).trimmed();
        ffRec->deleteLater();ffRec=nullptr;
        if(!recording||recBackend!=RecBackend::FfmpegCopy)return;
        const qint64 sz=QFileInfo(recPath).size();
        if(exitCode!=0&&sz<=4096){
            QFile::remove(recPath);
            handleRecordingFailure(errOut.isEmpty()?QString("ffmpeg code %1").arg(exitCode):errOut.section('\n',0,0));
            return;
        }
        const QString donePath=recPath;
        recording=false;recBackend=RecBackend::None;recActiveId=0;recTimer.invalidate();
        restoreSubtitleOverride();
        emit recordingChanged(false,donePath,sz>0
            ?QString("Enregistrement terminé : %1 (%2)").arg(QFileInfo(donePath).fileName(),formatByteSize(sz))
            :QString("Enregistrement terminé."));
        emit playbackStateChanged();
    });
    ffRec->start(ffmpegBin,args);
    if(!ffRec->waitForStarted(3000)){
        ffRec->deleteLater();ffRec=nullptr;
        return false;
    }
    recBackend=RecBackend::FfmpegCopy;
    recActiveId=0;
    recPath=targetPath;
    qInfo().noquote()<<"AutoIPTV enregistrement via ffmpeg (copie sans perte MKV) :"<<recPath;
    return true;
}
void Player::handleRecordingFailure(const QString& reason){
    if(!recording)return;
    const qint64 sz=QFileInfo(recPath).size();
    const bool isStub=sz<=4096;
    if(isStub){
        QFile::remove(recPath);
        if(recBackend==RecBackend::DumpCache){
            qWarning().noquote()<<"AutoIPTV : dump-cache MKV en échec ("<<reason<<"), nouvel essai sans pistes sous-titres incompatibles";
            if(startDumpCache(recPath,true,RecBackend::DumpCacheNoSub))return;
        }
        if(recBackend==RecBackend::DumpCache||recBackend==RecBackend::DumpCacheNoSub){
            qWarning().noquote()<<"AutoIPTV : dump-cache MKV en échec ("<<reason<<"), bascule vers copie lossless ffmpeg MKV";
            restoreSubtitleOverride();
            if(startFfmpegRecording(recPath))return;
            // No ffmpeg binary available: try open lossless MPEG-TS (.ts) via libmpv
            QString tsPath=recPath;
            if(tsPath.endsWith(QStringLiteral(".mkv"),Qt::CaseInsensitive))tsPath.chop(4);
            tsPath+=QStringLiteral(".ts");
            qWarning().noquote()<<"AutoIPTV : ffmpeg absent, bascule vers enregistrement lossless MPEG-TS (.ts)";
            if(startDumpCache(tsPath,true,RecBackend::DumpCacheTs))return;
        }
        if(recBackend==RecBackend::FfmpegCopy){
            QString tsPath=recPath;
            if(tsPath.endsWith(QStringLiteral(".mkv"),Qt::CaseInsensitive))tsPath.chop(4);
            tsPath+=QStringLiteral(".ts");
            if(startDumpCache(tsPath,true,RecBackend::DumpCacheTs))return;
        }
    }
    const QString failedPath=recPath;
    recording=false;recBackend=RecBackend::None;recActiveId=0;recTimer.invalidate();
    restoreSubtitleOverride();
    emit recordingChanged(false,failedPath,QString("Erreur d'enregistrement (%1)").arg(reason));
    emit playbackStateChanged();
}
bool Player::startRecording(const QString& dirPath,const QString& programTitle,QString* errorOut){
    if(!active||!mpv||!loaded){
        if(errorOut)*errorOut=QStringLiteral("Aucun flux actif à enregistrer.");
        return false;
    }
    if(recording)return true;
    QString err;
    if(!prepareWritableDirectory(dirPath,&err,nullptr)){
        if(errorOut)*errorOut=err;
        return false;
    }
    const QString target=buildRecordingFilePath(dirPath,channel.name,programTitle);
    const bool dropBadSubs=hasIncompatibleSubTrack();
    const RecBackend initialBackend=dropBadSubs?RecBackend::DumpCacheNoSub:RecBackend::DumpCache;
    if(!startDumpCache(target,dropBadSubs,initialBackend)){
        restoreSubtitleOverride();
        if(!startFfmpegRecording(target)){
            if(errorOut)*errorOut=QStringLiteral("Impossible de démarrer l'enregistrement sur ce flux.");
            return false;
        }
    }
    recording=true;
    recTimer.start();
    qInfo().noquote()<<"AutoIPTV enregistrement démarré :"<<recPath;
    emit recordingChanged(true,recPath,QString("Enregistrement démarré : %1").arg(QFileInfo(recPath).fileName()));
    emit playbackStateChanged();
    return true;
}
void Player::stopRecording(){
    if(!recording)return;
    const QString finishedPath=recPath;
    const RecBackend backend=recBackend;
    recording=false;recBackend=RecBackend::None;recActiveId=0;recTimer.invalidate();
    if(backend==RecBackend::FfmpegCopy&&ffRec){
        QProcess* proc=ffRec;ffRec=nullptr;
        proc->disconnect(this);
        if(proc->state()==QProcess::Running){
            proc->write("q\n");
            proc->closeWriteChannel();
            if(!proc->waitForFinished(3500)){
                proc->terminate();
                if(!proc->waitForFinished(1500)){proc->kill();proc->waitForFinished(500);}
            }
        }
        proc->deleteLater();
    }else if(mpv){
        const char* stopCmd[]={"dump-cache","0","no","",nullptr};
        mpv_command(mpv,stopCmd);
    }
    restoreSubtitleOverride();
    const qint64 sz=QFileInfo(finishedPath).size();
    qInfo().noquote()<<"AutoIPTV enregistrement arrêté :"<<finishedPath<<"("<<sz<<"o)";
    emit recordingChanged(false,finishedPath,sz>0
        ?QString("Enregistrement sauvegardé : %1 (%2)").arg(QFileInfo(finishedPath).fileName(),formatByteSize(sz))
        :QString("Enregistrement arrêté : %1").arg(QFileInfo(finishedPath).fileName()));
    emit playbackStateChanged();
}
qint64 Player::recordingBytes() const {
    if(recPath.isEmpty())return 0;
    QFileInfo fi(recPath);
    return fi.exists()?fi.size():0;
}
QList<Track> Player::tracks()const{
    QList<Track> out;if(!mpv)return out;mpv_node list;if(mpv_get_property(mpv,"track-list",MPV_FORMAT_NODE,&list)<0)return out;
    if(list.format==MPV_FORMAT_NODE_ARRAY)for(int i=0;i<list.u.list->num;++i){auto n=list.u.list->values[i];if(n.format!=MPV_FORMAT_NODE_MAP)continue;Track t;QString lang;
        for(int k=0;k<n.u.list->num;++k){auto key=QByteArray(n.u.list->keys[k]);auto v=n.u.list->values[k];
            if(key=="type"&&v.format==MPV_FORMAT_STRING)t.type=QString::fromUtf8(v.u.string);
            if(key=="id"&&v.format==MPV_FORMAT_INT64)t.id=v.u.int64;
            if(key=="title"&&v.format==MPV_FORMAT_STRING)t.label=QString::fromUtf8(v.u.string);
            if(key=="lang"&&v.format==MPV_FORMAT_STRING)lang=QString::fromUtf8(v.u.string);
            if(key=="selected"&&v.format==MPV_FORMAT_FLAG)t.selected=v.u.flag;
        }if(t.type=="audio"||t.type=="sub"){if(t.label.isEmpty())t.label=lang.isEmpty()?QString("Piste %1").arg(t.id):lang;out<<t;}
    }mpv_free_node_contents(&list);return out;
}
void Player::selectTrack(const QString& type,qint64 id){if(!mpv)return;auto value=id<0?QByteArray("no"):QByteArray::number(id);mpv_set_property_string(mpv,type=="audio"?"aid":"sid",value.constData());}
void Player::setMuted(bool value){muted=value;if(mpv)mpv_set_property_string(mpv,"mute",value?"yes":"no");}
void Player::setVolume(int percent){volume=qBound(0,percent,100);if(mpv)mpv_set_property_string(mpv,"volume",QByteArray::number(volume).constData());}
