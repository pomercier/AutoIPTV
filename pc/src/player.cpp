#include "player.h"
#include <QOpenGLWidget>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPainter>
#include <QVBoxLayout>
#include <QGuiApplication>
#include <QPointer>
#include <QDebug>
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
Player::Player(QWidget* parent,bool testAudioOutput):QWidget(parent),testAudio(testAudioOutput){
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
    opt("network-timeout","8");opt("cache","yes");opt("demuxer-max-bytes","64MiB");opt("demuxer-max-back-bytes","16MiB");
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
    if(!active||software&&render)return;
    rendererDeadline.stop();startup.stop();poll.stop();
    qWarning().noquote()<<"AutoIPTV :"<<reason<<"— bascule vers le rendu compatible";
    // A backend error is not a dead channel. Reset only this playback.
    if(mpv){const char* stopCmd[]={"stop",nullptr};mpv_command(mpv,stopCmd);}
    if(gl){if(render&&gl->isValid()){gl->makeCurrent();freeRender();gl->doneCurrent();}gl->hide();auto old=gl;gl=nullptr;if(old->context())QObject::disconnect(old->context(),nullptr,old,nullptr);old->deleteLater();}
    if(render)freeRender();
    software=true;loading=false;loaded=false;entry=-1;started=false;firstFrame=false;continuous.invalidate();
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
    // replace is atomic playlist manipulation; never queue a stop behind a new load.
    active=false;startup.stop();poll.stop();rendererDeadline.stop();continuous.invalidate();
    channel=c;active=true;started=false;failed=false;healthReported=false;loading=false;loaded=false;firstFrame=false;startSeen=false;entry=-1;++generation;
    startBudget.start();frame=QImage();update();emit message("Connexion…");
    if(!initializeCore()){fail("Lecteur MPV indisponible : "+engineError,false);return;}
    prepareRenderer();
}
void Player::startLoad(){
    if(!active||!mpv||!render||loading)return;
    loading=true;loaded=false;startSeen=false;entry=-1;
    auto agent=(channel.agent.isEmpty()?"AutoIPTV/1.0":channel.agent).toUtf8(),ref=channel.referer.toUtf8(),url=channel.url.toUtf8();
    mpv_set_property_string(mpv,"user-agent",agent.constData());mpv_set_property_string(mpv,"referrer",ref.constData());mpv_set_property_string(mpv,"pause","no");
    const char* cmd[]={"loadfile",url.constData(),"replace",nullptr};
    int ret=mpv_command(mpv,cmd);if(ret<0){fail(QString("Impossible de lancer le flux (%1)").arg(mpv_error_string(ret)),false);return;}
    mpv_get_property(mpv,"playlist/0/id",MPV_FORMAT_INT64,&entry);
    qInfo()<<"AutoIPTV ouverture flux, rendu"<<rendererName()<<"entrée"<<entry;startup.start(qMax(1,8000-int(startBudget.elapsed())));poll.start();
}
void Player::stop(){
    active=false;loading=false;loaded=false;startup.stop();poll.stop();rendererDeadline.stop();continuous.invalidate();
    if(mpv){const char* cmd[]={"stop",nullptr};mpv_command(mpv,cmd);}
    frame=QImage();update();
}
void Player::fail(const QString& err,bool streamFailure){
    if(!active||failed)return;failed=true;qWarning().noquote()<<err;
    if(streamFailure)emit health(channel,false);emit message(err);stop();
}
void Player::events(){
    if(!mpv)return;
    for(;;){auto e=mpv_wait_event(mpv,0);if(e->event_id==MPV_EVENT_NONE)break;
        if(e->event_id==MPV_EVENT_START_FILE&&active){auto f=static_cast<mpv_event_start_file*>(e->data);if(entry<0)entry=f->playlist_entry_id;if(f->playlist_entry_id==entry){startSeen=true;loaded=false;}}
        if(e->event_id==MPV_EVENT_FILE_LOADED&&active&&loading&&startSeen){int64_t id=-1;mpv_get_property(mpv,"playlist/0/id",MPV_FORMAT_INT64,&id);if(id==entry||entry<0){loaded=true;if(entry<0)entry=id;}}
        if(e->event_id==MPV_EVENT_END_FILE&&active){auto f=static_cast<mpv_event_end_file*>(e->data);qInfo()<<"AutoIPTV fin entrée"<<f->playlist_entry_id<<"courante"<<entry<<"raison"<<f->reason<<"erreur"<<f->error;if(f->playlist_entry_id!=entry)continue;
            if(f->reason==MPV_END_FILE_REASON_ERROR){
                if(f->error==MPV_ERROR_VO_INIT_FAILED&&!software){QTimer::singleShot(0,this,[this,g=generation]{if(active&&g==generation)fallback("Échec de sortie vidéo");});}
                else fail(QString("Flux indisponible (%1)").arg(mpv_error_string(f->error)),f->error!=MPV_ERROR_VO_INIT_FAILED&&f->error!=MPV_ERROR_AO_INIT_FAILED);
            }else if(f->reason==MPV_END_FILE_REASON_EOF){if(started){emit message("Flux terminé");stop();}else fail("Flux terminé avant démarrage");}
        }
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
