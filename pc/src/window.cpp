#include "window.h"
#include "version.h"
#include <QDesktopServices>
#include <QStorageInfo>
#include <algorithm>
static const QColor BG("#070A0F"), PANEL("#101520"), PANELLIGHT("#171F2E"), ACCENT("#00E5FF"), EMERALD("#00E676"), MUTED("#94A3B8"), HAIR(255,255,255,26);
static const QString FAV = QStringLiteral("★ Favoris");
static qint64 now(){return QDateTime::currentSecsSinceEpoch();}
static QTimeZone resolveZone(const QString& id) {
    if (id.isEmpty() || id == "auto") return QTimeZone::systemTimeZone();
    QString s = id.trimmed();
    QRegularExpression re("^(?:UTC|GMT)?\\s*([+-])(\\d{1,2})(?::?(\\d{2}))?$", QRegularExpression::CaseInsensitiveOption);
    auto m = re.match(s);
    if (m.hasMatch()) {
        int sign = m.captured(1) == "-" ? -1 : 1;
        int hours = m.captured(2).toInt();
        int mins = m.captured(3).isEmpty() ? 0 : m.captured(3).toInt();
        return QTimeZone(sign * (hours * 3600 + mins * 60));
    }
    QTimeZone tz(s.toUtf8());
    return tz.isValid() ? tz : QTimeZone::systemTimeZone();
}
static QString timeAt(qint64 t, const QString& zoneId){return QDateTime::fromSecsSinceEpoch(t, resolveZone(zoneId)).toString("HH:mm");}
static const Program* current(const Programs& p,qint64 t){for(auto i=p.crbegin();i!=p.crend();++i)if(i->start<=t&&i->end>t)return &*i;return nullptr;}
static const Program* next(const Programs& p,qint64 t){for(auto& e:p)if(e.start>t)return &e;return nullptr;}
static QString titleOf(const Program* p){return p?p->title:"—";}
static QColor genreColor(const QString& cat){
    auto c=cat.toLower();auto has=[&](std::initializer_list<const char*> l){for(auto s:l)if(c.contains(QString::fromUtf8(s)))return true;return false;};
    if(has({"news","actualit","nouvelles","info"}))return QColor("#F43F5E");
    if(has({"sport"}))return QColor("#00E676");
    if(has({"movie","film","cinéma","cinema","series","série","entertainment","divertissement"}))return QColor("#A855F7");
    if(has({"documentary","docu","science","education","éducation","culture","history"}))return QColor("#F59E0B");
    if(has({"kids","children","jeunesse","animation","family"}))return QColor("#EC4899");
    if(has({"general","généraliste"}))return QColor("#38BDF8");
    return ACCENT;
}
static QPushButton* button(const QString& s,QWidget* p=nullptr){auto b=new QPushButton(s,p);b->setCursor(Qt::PointingHandCursor);b->setFocusPolicy(Qt::StrongFocus);return b;}
static QLabel* label(const QString& s,int size=15,QString color="#FFFFFF"){auto l=new QLabel(s);l->setTextFormat(Qt::PlainText);l->setStyleSheet(QString("font-size:%1px;color:%2;").arg(size).arg(color));return l;}
static void blank(QLayout* l){while(auto i=l->takeAt(0)){if(i->widget())i->widget()->deleteLater();delete i;}}
static void pxFont(QPainter* p,int px,bool bold=false){auto f=p->font();f.setPixelSize(px);f.setBold(bold);p->setFont(f);}
static void repolish(QWidget* w){w->style()->unpolish(w);w->style()->polish(w);}

class Header:public QWidget{
    Window* w;
public:explicit Header(Window* win):w(win){setFixedHeight(34);}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.fillRect(rect(),PANEL);p.setPen(ACCENT);pxFont(&p,13,true);p.drawText(QRect(12,0,CH_COL-20,height()),Qt::AlignVCenter,"Guide Télé");
        QRect tl(CH_COL,0,width()-CH_COL,height());p.fillRect(QRect(CH_COL-1,0,1,height()),HAIR);p.setClipRect(tl);pxFont(&p,12,true);
        for(int m=0;m<TOTAL_MIN;m+=30){int x=tl.x()+int(m*PX_PER_MIN)-w->scrollX();if(x+int(30*PX_PER_MIN)<tl.x()||x>tl.right())continue;p.fillRect(QRect(x,0,1,height()),HAIR);p.setPen(QColor("#CBD5E1"));p.drawText(QRect(x+8,0,120,height()),Qt::AlignVCenter,timeAt(w->timelineStart()+m*60,w->zone()));}
        int nx=tl.x()+int((now()-w->timelineStart())/60.0*PX_PER_MIN)-w->scrollX();if(nx>=tl.x()-30&&nx<=tl.right()+30){QRect b(nx-26,height()-16,52,16);p.fillRect(b,ACCENT);p.setPen(BG);pxFont(&p,9,true);p.drawText(b,Qt::AlignCenter,"MAINT.");}
    }
};
class GuideDelegate:public QStyledItemDelegate{
    Window* w;
public:explicit GuideDelegate(Window* win):QStyledItemDelegate(win),w(win){}
    QSize sizeHint(const QStyleOptionViewItem&,const QModelIndex&)const override{return {100,ROW_H};}
    void paint(QPainter* p,const QStyleOptionViewItem& opt,const QModelIndex& idx)const override{
        const auto row=idx.row();if(row<0||row>=w->entries().size()){QStyledItemDelegate::paint(p,opt,idx);return;}
        const auto& c=w->entries()[row];const auto& progs=w->guide()[row];auto r=opt.rect;bool sel=opt.state&QStyle::State_Selected;auto t=now();
        p->save();p->setRenderHint(QPainter::TextAntialiasing);p->fillRect(r,BG);p->fillRect(QRect(r.x(),r.bottom(),r.width(),1),HAIR);
        QRect ch(r.x(),r.y(),CH_COL,r.height());p->fillRect(ch,sel?QColor(0,229,255,30):PANEL);if(sel)p->fillRect(QRect(ch.x(),ch.y(),3,ch.height()),ACCENT);p->fillRect(QRect(ch.right(),ch.y(),1,ch.height()),HAIR);
        pxFont(p,11,true);p->setPen(sel?ACCENT:MUTED);p->drawText(QRect(ch.x()+10,ch.y(),30,ch.height()),Qt::AlignVCenter,QString::number(row+1).rightJustified(3,'0'));
        int nameX=ch.x()+44;auto pix=w->logo(c.logo);if(!pix.isNull()){p->drawPixmap(QRect(nameX,ch.center().y()-16,32,32),pix);nameX+=40;}
        int tw=ch.right()-nameX-22;pxFont(p,13,true);p->setPen(Qt::white);p->drawText(QRect(nameX,ch.y()+10,tw,20),Qt::AlignVCenter,QFontMetrics(p->font()).elidedText(c.name,Qt::ElideRight,tw));
        pxFont(p,10);QStringList meta;for(const auto& m:{c.language,c.country})if(!m.isEmpty()&&m!="Autres")meta<<m;
        if(c.failures>=1){p->setPen(QColor("#F59E0B"));p->drawText(QRect(nameX,ch.y()+32,tw,16),Qt::AlignVCenter,"Flux instable");}else if(!meta.isEmpty()){p->setPen(MUTED);p->drawText(QRect(nameX,ch.y()+32,tw,16),Qt::AlignVCenter,QFontMetrics(p->font()).elidedText(meta.join(" • "),Qt::ElideRight,tw));}
        if(c.favorite){pxFont(p,15);p->setPen(QColor("#F59E0B"));p->drawText(QRect(ch.right()-22,ch.y(),20,ch.height()),Qt::AlignCenter,"★");}
        QRect tl(r.x()+CH_COL,r.y(),r.width()-CH_COL,r.height());p->setClipRect(tl);
        qint64 start=w->timelineStart();int sx=w->scrollX();const Program* selP=sel?w->selectedProgram(row):nullptr;bool any=false;
        for(auto& pr:progs){int x0=tl.x()+int((pr.start-start)/60.0*PX_PER_MIN)-sx,x1=tl.x()+int((pr.end-start)/60.0*PX_PER_MIN)-sx;if(x1<tl.x()||x0>tl.right())continue;any=true;
            int x0c=qMax(x0,tl.x()-2000);QRect cell(x0c,tl.y()+4,qMax(46,x1-x0c-3),tl.height()-8);bool live=pr.start<=t&&pr.end>t,past=pr.end<=t,focus=selP==&pr;
            p->fillRect(cell,focus?QColor(0,229,255,40):live?PANELLIGHT:past?QColor(16,21,32,150):PANEL);p->fillRect(QRect(cell.x(),cell.y(),3,cell.height()),genreColor(c.category));
            p->setPen(QPen(focus?ACCENT:HAIR,focus?2:1));p->setBrush(Qt::NoBrush);p->drawRect(cell.adjusted(0,0,-1,-1));
            int textX=qMax(cell.x(),tl.x())+9,textW=cell.right()-textX-5;if(textW>10){pxFont(p,12,true);p->setPen(past?MUTED:QColor(Qt::white));p->drawText(QRect(textX,cell.y()+5,textW,16),Qt::AlignVCenter,QFontMetrics(p->font()).elidedText(pr.title,Qt::ElideRight,textW));
                pxFont(p,10);p->setPen(MUTED);p->drawText(QRect(textX,cell.y()+22,textW,14),Qt::AlignVCenter,timeAt(pr.start,w->zone())+" – "+timeAt(pr.end,w->zone()));}
            if(live){QRect bar(cell.x(),cell.bottom()-2,cell.width(),2);p->fillRect(bar,QColor(255,255,255,40));bar.setWidth(int(bar.width()*double(t-pr.start)/(pr.end-pr.start)));p->fillRect(bar,ACCENT);}}
        if(!any){pxFont(p,12);p->setPen(MUTED);p->drawText(tl.adjusted(12,0,0,0),Qt::AlignVCenter,"Horaire non disponible");}
        int nx=tl.x()+int((t-start)/60.0*PX_PER_MIN)-sx;p->fillRect(QRect(nx,tl.y(),2,tl.height()),QColor(0,229,255,220));
        p->restore();
    }
};
Window::Window(QString database,bool demoMode):dbPath(std::move(database)),store(std::make_unique<Store>(dbPath)),prefs(demoMode?dbPath+".ini":QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)+"/pc.ini",QSettings::IniFormat),demo(demoMode){
    setWindowTitle("AutoIPTV — Guide TV");resize(1280,720);setMinimumSize(980,560);
    setStyleSheet(R"(QWidget{background:#070A0F;color:white;font-family:Inter,Sans Serif;font-size:14px;}
QPushButton{background:#101520;border:1px solid rgba(255,255,255,26);border-radius:8px;padding:8px 12px;text-align:left;}
QPushButton:focus{background:rgba(0,229,255,40);border:2px solid #00E5FF;} QPushButton:hover{background:#171F2E;} QPushButton:disabled{color:#475569;}
QPushButton[pill="true"]{border-radius:15px;padding:6px 14px;color:#CBD5E1;font-weight:600;font-size:13px;}
QPushButton[on="true"]{border:1px solid #00E5FF;background:rgba(0,229,255,38);color:#00E5FF;}
QPushButton[accent="true"]{color:#00E5FF;border-color:rgba(0,229,255,90);background:rgba(0,229,255,25);}
QPushButton[danger="true"]{color:#F43F5E;border-color:rgba(244,63,94,90);background:rgba(244,63,94,35);}
QComboBox{background:#101520;border:1px solid rgba(255,255,255,26);border-radius:8px;padding:7px 10px;} QComboBox:focus{border:2px solid #00E5FF;} QComboBox QAbstractItemView{background:#101520;selection-background-color:#0E3A44;}
QLineEdit{background:#101520;border:1px solid rgba(255,255,255,26);border-radius:8px;padding:8px 10px;} QLineEdit:focus{border:2px solid #00E5FF;}
QListWidget{border:1px solid rgba(255,255,255,26);border-radius:10px;outline:0;} QListWidget::item{padding:0;}
QProgressBar{background:rgba(255,255,255,26);border:0;border-radius:2px;min-height:4px;max-height:4px;} QProgressBar::chunk{background:#00E5FF;border-radius:2px;}
QScrollArea{border:0;} QScrollBar:vertical{background:#070A0F;width:7px;margin:0;} QScrollBar::handle:vertical{background:#222C3F;border-radius:3px;min-height:22px;} QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
QMenu{background:#101520;} QMenu::item:selected{background:#0E3A44;})");
    config.m3uUrls=deduplicateUrls(prefs.value("m3uUrls",defaultM3uUrls().join('\n')).toString().split('\n',Qt::SkipEmptyParts));if(config.m3uUrls.isEmpty())config.m3uUrls=defaultM3uUrls();
    config.epgUrls=deduplicateUrls(prefs.value("epgUrls",defaultEpgUrls().join('\n')).toString().split('\n',Qt::SkipEmptyParts));config.hide=prefs.value("hide",true).toBool();
    config.previewMuted=prefs.value("previewMuted",false).toBool();config.previewVolume=qBound(0,prefs.value("previewVolume",50).toInt(),100);
    config.timeZone=prefs.value("timeZone","America/Toronto").toString().trimmed(); if(config.timeZone.isEmpty()) config.timeZone="America/Toronto";
    config.language=prefs.value("language","auto").toString().trimmed(); if(config.language.isEmpty()) config.language="auto";
    config.recordingDir=prefs.value("recordingDir","").toString().trimmed();
    pages=new QStackedWidget;setCentralWidget(pages);buildGuide();buildSettings();buildPlayer();pages->setCurrentWidget(guidePage);
    qApp->installEventFilter(this);refresh();
    worker=new Synchronizer(dbPath);worker->moveToThread(&workerThread);connect(&workerThread,&QThread::finished,worker,&QObject::deleteLater);connect(worker,&Synchronizer::finished,this,&Window::syncFinished);workerThread.start();
    refreshTimer.setInterval(15000);connect(&refreshTimer,&QTimer::timeout,this,[this]{if(pages->currentWidget()==guidePage)refresh();else if(playIndex>=0)updatePlayer();});refreshTimer.start();
    syncTimer.setInterval(60000);connect(&syncTimer,&QTimer::timeout,this,[this]{requestSync();});if(!demo){syncTimer.start();QTimer::singleShot(100,this,[this]{requestSync();});}
    QTimer::singleShot(200,this,[this]{scrollNow();});
}
Window::~Window(){qApp->removeEventFilter(this);workerThread.requestInterruption();workerThread.quit();workerThread.wait();}
void Window::closeEvent(QCloseEvent* e){stopPreview();player->stop();workerThread.requestInterruption();QMainWindow::closeEvent(e);}
qint64 Window::timelineStart()const{return now()/1800*1800-2*3600;}
QStringList Window::sources()const{return config.epgUrls;}
int Window::maxScroll()const{return qMax(0,int(TOTAL_MIN*PX_PER_MIN)-(list->viewport()->width()-CH_COL));}
void Window::setScrollX(int v){hx=qBound(0,v,maxScroll());list->viewport()->update();header->update();}
void Window::scrollNow(){setScrollX(int((now()-timelineStart())/60.0*PX_PER_MIN)-120);}
void Window::ensureVisible(const Program& p){int x0=int((p.start-timelineStart())/60.0*PX_PER_MIN),x1=int((p.end-timelineStart())/60.0*PX_PER_MIN),vw=list->viewport()->width()-CH_COL;if(x0<hx)setScrollX(x0-10);else if(x1>hx+vw)setScrollX(x1-vw+10);}
const Program* Window::selectedProgram(int row)const{
    if(row<0||row>=schedules.size())return nullptr;const auto& p=schedules[row];auto t=selMid>0?selMid:now();
    for(auto& e:p)if(e.start<=t&&e.end>t)return &e;
    if(auto c=current(p,now()))return c;return next(p,now());
}
void Window::buildGuide(){
    guidePage=new QWidget;pages->addWidget(guidePage);auto root=new QVBoxLayout(guidePage);root->setContentsMargins(16,12,16,10);root->setSpacing(8);
    // --- Panneau de détails (chaîne / émission sélectionnée) ---
    auto det=new QFrame;det->setObjectName("detail");det->setStyleSheet("#detail{background:#101520;border:1px solid rgba(255,255,255,26);border-radius:12px;} #detail QLabel{background:transparent;}");
    auto dl=new QHBoxLayout(det);dl->setContentsMargins(14,10,14,10);dl->setSpacing(14);
    previewHost=new QFrame;previewHost->setFixedSize(224,126);previewHost->setStyleSheet("background:#000;border:1px solid rgba(255,255,255,26);border-radius:10px;");
    auto previewStack=new QStackedLayout(previewHost);previewStack->setStackingMode(QStackedLayout::StackAll);previewStack->setContentsMargins(0,0,0,0);
    preview=new Player(previewHost,false,false);preview->setMuted(config.previewMuted);preview->setVolume(config.previewVolume);preview->setFocusPolicy(Qt::NoFocus);previewStack->addWidget(preview);
    auto previewOverlay=new QWidget;previewOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);previewOverlay->setAttribute(Qt::WA_TranslucentBackground);previewOverlay->setStyleSheet("background:transparent;");
    auto previewLayout=new QVBoxLayout(previewOverlay);previewLayout->setContentsMargins(0,0,0,0);previewLayout->addStretch();
    previewCaption=new QLabel("");previewCaption->setTextFormat(Qt::PlainText);previewCaption->setStyleSheet("background:rgba(0,0,0,190);color:#FFFFFF;font-size:11px;padding:5px 7px;");previewLayout->addWidget(previewCaption);
    previewStack->addWidget(previewOverlay);previewStack->setCurrentWidget(previewOverlay);dl->addWidget(previewHost);
    previewTimer.setSingleShot(true);previewTimer.setInterval(400);connect(&previewTimer,&QTimer::timeout,this,[this]{
        if(pages->currentWidget()!=guidePage||demo||list->currentRow()<0||list->currentRow()>=visible.size())return;
        const auto& c=visible[list->currentRow()];
        if(c.id!=previewChannelId||c.url!=previewChannelUrl)return;
        if(preview)preview->open(c);
    });
    auto col=new QVBoxLayout;col->setSpacing(3);detHead=new QLabel;detHead->setTextFormat(Qt::RichText);detHead->setStyleSheet("font-size:13px;color:#FFFFFF;");col->addWidget(detHead);
    detTitle=label("",20);detTitle->setStyleSheet("font-size:20px;font-weight:800;color:#FFFFFF;");col->addWidget(detTitle);
    detDesc=label("",12,"#CBD5E1");detDesc->setWordWrap(true);detDesc->setMaximumHeight(34);col->addWidget(detDesc);
    detStatus=label("",11,"#00E676");col->addWidget(detStatus);detBar=new QProgressBar;detBar->setRange(0,1000);detBar->setTextVisible(false);detBar->setMaximumWidth(420);col->addWidget(detBar);dl->addLayout(col,1);
    auto bc=new QVBoxLayout;detWatch=button("▶ Watch");detWatch->setProperty("on",true);detFav=button("☆ Favori");bc->addWidget(detWatch);bc->addWidget(detFav);bc->addStretch();dl->addLayout(bc);root->addWidget(det);
    connect(detWatch,&QPushButton::clicked,this,[this]{play(list->currentRow());});connect(detFav,&QPushButton::clicked,this,[this]{toggleFavorite(list->currentRow());});
    // --- Ligne A : recherche + pastilles de catégories + horloge ---
    auto rowA=new QHBoxLayout;rowA->setSpacing(10);search=new QLineEdit;search->setFixedWidth(250);search->setPlaceholderText("🔍 Chaîne, pays, émission…  ( / )");rowA->addWidget(search);connect(search,&QLineEdit::textChanged,this,[this]{refresh();});
    auto pillScroll=new QScrollArea;pillScroll->setFixedHeight(44);pillScroll->setWidgetResizable(true);pillScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);pillScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);pillScroll->setFrameShape(QFrame::NoFrame);
    auto pillBox=new QWidget;pillLay=new QHBoxLayout(pillBox);pillLay->setContentsMargins(0,2,0,2);pillLay->setSpacing(6);pillScroll->setWidget(pillBox);rowA->addWidget(pillScroll,1);
    clock=label("",14);clock->setStyleSheet("font-size:14px;font-weight:700;color:#FFFFFF;");rowA->addWidget(clock);root->addLayout(rowA);
    // --- Ligne B : filtres + contrôles temporels + paramètres ---
    auto rowB=new QHBoxLayout;rowB->setSpacing(8);
    auto mk=[&](QComboBox*& box){box=new QComboBox;box->setMinimumWidth(180);box->setFocusPolicy(Qt::StrongFocus);rowB->addWidget(box);connect(box,QOverload<int>::of(&QComboBox::activated),this,[this]{language=langBox->currentData().toString();country=countryBox->currentData().toString();refresh();});};
    mk(langBox);mk(countryBox);
    guideOnly=button("↺ Avec horaire TV");rowB->addWidget(guideOnly);connect(guideOnly,&QPushButton::clicked,this,[this]{onlyGuide=!onlyGuide;refresh();});
    clearBtn=button("✕ Réinitialiser");clearBtn->setProperty("danger",true);clearBtn->setVisible(false);rowB->addWidget(clearBtn);connect(clearBtn,&QPushButton::clicked,this,[this]{language.clear();country.clear();category.clear();onlyGuide=false;search->clear();refresh();});
    rowB->addStretch();
    auto m1=button("−1h"),mn=button("Maintenant"),p1=button("+1h");mn->setProperty("on",true);for(auto b:{m1,mn,p1})rowB->addWidget(b);
    connect(m1,&QPushButton::clicked,this,[this]{setScrollX(hx-int(60*PX_PER_MIN));});connect(p1,&QPushButton::clicked,this,[this]{setScrollX(hx+int(60*PX_PER_MIN));});connect(mn,&QPushButton::clicked,this,[this]{scrollNow();});
    auto sb=button("⚙ Sources M3U / Paramètres");sb->setProperty("accent",true);rowB->addWidget(sb);connect(sb,&QPushButton::clicked,this,[this]{openSettings();});root->addLayout(rowB);
    // --- Grille ---
    header=new Header(this);root->addWidget(header);empty=label("",15,"#94A3B8");empty->setWordWrap(true);root->addWidget(empty);
    list=new QListWidget;list->setUniformItemSizes(true);list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);list->setMouseTracking(true);list->setContextMenuPolicy(Qt::CustomContextMenu);list->setItemDelegate(new GuideDelegate(this));root->addWidget(list,1);
    connect(list,&QListWidget::itemActivated,this,[this](QListWidgetItem*){play(list->currentRow());});
    connect(list,&QListWidget::currentRowChanged,this,[this](int){updateDetail();list->viewport()->update();});
    connect(list,&QListWidget::customContextMenuRequested,this,[this](QPoint pos){auto i=list->itemAt(pos);if(!i||visible.isEmpty())return;QMenu m;auto a=m.addAction("Ajouter / retirer des favoris");if(m.exec(list->viewport()->mapToGlobal(pos))==a)toggleFavorite(list->row(i));});
    // --- Pied de page ---
    auto foot=new QHBoxLayout;foot->addWidget(label("◄ ► émissions   ▲ ▼ chaînes   Entrée : regarder   Entrée long / F : favori   / : rechercher   Échap : réinitialiser",11,"#94A3B8"),1);count=label("",11,"#CBD5E1");foot->addWidget(count);root->addLayout(foot);
    list->setFocus();
}
void Window::openSettings(){stopPreview();refreshSettings();pages->setCurrentWidget(settingsPage);force->setFocus();}
void Window::updateDetail(){
    int row=list->currentRow();
    if(row<0||row>=visible.size()){stopPreview();if(previewCaption)previewCaption->clear();detHead->setText("");detTitle->setText("Aucune chaîne sélectionnée");detDesc->setText("Sélectionnez une chaîne dans le guide ci-dessous.");detStatus->clear();detBar->setVisible(false);detWatch->setEnabled(false);detFav->setEnabled(false);return;}
    const auto& c=visible[row];auto prog=selectedProgram(row);auto t=now();detWatch->setEnabled(true);detFav->setEnabled(true);detFav->setText(c.favorite?"★ Dans vos favoris":"☆ Favori");
    logo(c.logo);
    QString head=QString("<span style='color:#00E5FF;font-weight:700'>%1</span> &nbsp;<b>%2</b>").arg(QString::number(row+1).rightJustified(3,'0'),c.name.toHtmlEscaped());
    if(prog)head+=QString(" &nbsp;<span style='color:#CBD5E1;background:#171F2E'>&nbsp;%1 – %2&nbsp;</span>").arg(timeAt(prog->start,config.timeZone),timeAt(prog->end,config.timeZone));
    head+=QString(" &nbsp;<span style='color:%1'>%2</span>").arg(genreColor(c.category).name(),c.category.toHtmlEscaped());
    for(const auto& m:{c.language,c.country})if(!m.isEmpty()&&m!="Autres")head+=QString(" &nbsp;<span style='color:#94A3B8'>• %1</span>").arg(m.toHtmlEscaped());
    detHead->setText(head);detTitle->setText(prog?prog->title:"Horaire non disponible");
    detDesc->setText(prog?(prog->description.isEmpty()?"Aucune description disponible pour cette émission.":prog->description):"Aucune source EPG ne correspond à cette chaîne pour le moment.");
    detBar->setVisible(prog);detStatus->setVisible(prog);
    if(prog){bool live=prog->start<=t&&prog->end>t,past=prog->end<=t;int pct=live?int(100.0*(t-prog->start)/(prog->end-prog->start)):past?100:0;detBar->setValue(pct*10);
        if(live){detStatus->setText(QString("● En cours de diffusion  %1%").arg(pct));detStatus->setStyleSheet("font-size:11px;font-weight:600;color:#00E676;");}
        else if(past){detStatus->setText("Terminé");detStatus->setStyleSheet("font-size:11px;font-weight:600;color:#94A3B8;");}
        else{detStatus->setText(QString("À venir dans %1 min").arg(qMax<qint64>(1,(prog->start-t)/60)));detStatus->setStyleSheet("font-size:11px;font-weight:600;color:#F59E0B;");}}
    updatePreview();
}
void Window::stopPreview(){
    previewTimer.stop();
    if(preview&&(!previewChannelId.isEmpty()||!previewChannelUrl.isEmpty()))preview->stop();
    previewChannelId.clear();previewChannelUrl.clear();
}
void Window::updatePreview(){
    int row=list->currentRow();
    if(pages->currentWidget()!=guidePage||row<0||row>=visible.size()){
        stopPreview();if(previewCaption)previewCaption->clear();return;
    }
    const auto& c=visible[row];const Program* prog=selectedProgram(row);auto t=now();
    if(previewCaption){
        if(prog){bool live=prog->start<=t&&prog->end>t;previewCaption->setText(QString("%1\n%2 – %3%4").arg(prog->title,timeAt(prog->start,config.timeZone),timeAt(prog->end,config.timeZone),live?"":" (à venir)"));}
        else previewCaption->setText("Programme non disponible");
    }
    if(demo){stopPreview();return;}
    if(previewChannelId==c.id&&previewChannelUrl==c.url){return;}
    if(preview)preview->stop();
    previewChannelId=c.id;previewChannelUrl=c.url;
    previewTimer.start();
}
void Window::refresh(){
    QSignalBlocker block(list);
    QString selected=list->currentRow()>=0&&list->currentRow()<visible.size()?visible[list->currentRow()].id:"";int oldRow=list->currentRow();
    clock->setText(QDateTime::currentDateTime().toString("HH:mm"));
    auto all=store->channels();visible.clear();schedules.clear();list->clear();
    QList<Channel> pool;for(auto& c:all)if(!(config.hide&&c.failures>=2))pool<<c;
    auto lab=[](const QString& s){return s.isEmpty()?QString("Autres"):s;};
    QMap<QString,int> langs,countries,cats;int scoped=0,favs=0;
    for(auto& c:pool)langs[lab(c.language)]++;
    if(!language.isEmpty()&&!langs.contains(language))language.clear();
    for(auto& c:pool)if(language.isEmpty()||lab(c.language)==language)countries[lab(c.country)]++;
    if(!country.isEmpty()&&!countries.contains(country))country.clear();
    for(auto& c:pool)if((language.isEmpty()||lab(c.language)==language)&&(country.isEmpty()||lab(c.country)==country)){cats[lab(c.category)]++;++scoped;if(c.favorite)++favs;}
    if(!category.isEmpty()&&category!=FAV&&!cats.contains(category))category.clear();
    auto sorted=[](const QMap<QString,int>& m){QList<QPair<QString,int>> v;for(auto it=m.begin();it!=m.end();++it)v<<qMakePair(it.key(),it.value());std::sort(v.begin(),v.end(),[](const auto& a,const auto& b){return a.second!=b.second?a.second>b.second:a.first<b.first;});return v;};
    auto fill=[&](QComboBox* box,const QString& allLabel,const QMap<QString,int>& m,const QString& cur,const QString& caption){
        auto v=sorted(m);QString sig=caption+allLabel;for(auto& p:v)sig+="|"+p.first+":"+QString::number(p.second);QSignalBlocker blk(box);
        if(box->property("sig").toString()!=sig){box->clear();box->addItem(caption+" : "+allLabel,QString());for(auto& p:v)box->addItem(QString("%1 : %2 (%3)").arg(caption,p.first).arg(p.second),p.first);box->setProperty("sig",sig);}
        int idx=cur.isEmpty()?0:box->findData(cur);box->setCurrentIndex(qMax(0,idx));};
    fill(langBox,"Toutes",langs,language,"Langue");fill(countryBox,"Tous",countries,country,"Pays");
    // pastilles de catégories (reconstruites seulement si leur contenu change)
    {auto v=sorted(cats);QString sig=QString::number(scoped)+"|"+QString::number(favs);for(auto& p:v)sig+="|"+p.first+":"+QString::number(p.second);
        if(sig!=pillSig){blank(pillLay);auto add=[&](const QString& text,const QString& key,int n){auto b=button(QString("%1  %2").arg(text).arg(n));b->setProperty("pill",true);b->setProperty("key",key);connect(b,&QPushButton::clicked,this,[this,key]{category=key;refresh();});pillLay->addWidget(b);};
            add("Tout","",scoped);add(FAV,FAV,favs);for(auto& p:v)add(p.first,p.first,p.second);pillLay->addStretch();pillSig=sig;}
        for(int i=0;i<pillLay->count();++i)if(auto b=qobject_cast<QPushButton*>(pillLay->itemAt(i)->widget())){bool on=b->property("key").toString()==category;if(b->property("on").toBool()!=on){b->setProperty("on",on);repolish(b);}}}
    guideOnly->setText(onlyGuide?"↺ Avec horaire TV ✓":"↺ Avec horaire TV");guideOnly->setProperty("on",onlyGuide);repolish(guideOnly);
    clearBtn->setVisible(!language.isEmpty()||!country.isEmpty()||!category.isEmpty()||onlyGuide||!search->text().isEmpty());
    struct Row{Channel c;Programs p;};QList<Row> rows;auto hay=searchFold(search->text());auto t0=timelineStart();
    for(auto& c:pool){
        if(!language.isEmpty()&&lab(c.language)!=language)continue;if(!country.isEmpty()&&lab(c.country)!=country)continue;
        if(category==FAV){if(!c.favorite)continue;}else if(!category.isEmpty()&&lab(c.category)!=category)continue;
        Programs p;if(!c.epg.isEmpty())p=store->programs(c,t0,t0+TOTAL_MIN*60);
        if(!hay.isEmpty()){auto has=[&](const QString& s){return searchFold(s).contains(hay);};bool hit=has(c.name)||has(c.category)||has(c.country)||has(c.language);if(!hit)for(auto& e:p)if(has(e.title)||has(e.description)){hit=true;break;}if(!hit)continue;}
        if(onlyGuide&&p.isEmpty())continue;rows<<Row{c,p};
    }
    std::stable_sort(rows.begin(),rows.end(),[](const Row& a,const Row& b){bool fa=a.c.failures>0,fb=b.c.failures>0;if(fa!=fb)return fb;if(a.p.isEmpty()!=b.p.isEmpty())return b.p.isEmpty();return false;});
    int i=0,restore=-1,withGuide=0;
    for(auto& r:rows){visible<<r.c;schedules<<r.p;if(!r.p.isEmpty())++withGuide;list->addItem(r.c.name);if(r.c.id==selected)restore=i;++i;}
    if(restore>=0)oldRow=restore;
    if(list->count())list->setCurrentRow(qBound(0,oldRow,list->count()-1));
    count->setText(QString("%1 chaîne(s) • %2 avec horaire TV").arg(visible.size()).arg(withGuide));empty->setVisible(list->count()==0);empty->setText(syncing?"Synchronisation initiale des chaînes et des horaires TV en cours…":"Aucune chaîne ne correspond aux filtres sélectionnés.");
    block.unblock();updateDetail();header->update();list->viewport()->update();
}
void Window::toggleFavorite(int row){if(row>=0&&row<visible.size()){store->favorite(visible[row].id);refresh();}}
void Window::buildSettings(){
    settingsPage=new QWidget;pages->addWidget(settingsPage);auto shell=new QVBoxLayout(settingsPage);shell->setContentsMargins(28,28,28,28);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);shell->addWidget(scroll);auto body=new QWidget;scroll->setWidget(body);auto layout=new QVBoxLayout(body);layout->setSpacing(12);
    auto top=new QHBoxLayout;auto back=button("← Guide");top->addWidget(back);top->addWidget(label("Paramètres",28,"#00E5FF"),1);layout->addLayout(top);connect(back,&QPushButton::clicked,this,[this]{pages->setCurrentWidget(guidePage);refresh();});
    status=label("",15,"#94A3B8");status->setWordWrap(true);layout->addWidget(status);note=label("",15,"#00E5FF");note->setWordWrap(true);layout->addWidget(note);
    auto row=new QHBoxLayout;force=button("Forcer la mise à jour maintenant");auto reset=button("Réinitialiser les chaînes masquées");row->addWidget(force);row->addWidget(reset);layout->addLayout(row);connect(force,&QPushButton::clicked,this,[this]{requestSync(true);});connect(reset,&QPushButton::clicked,this,[this]{store->resetHealth();refreshSettings();});
    hide=button("");layout->addWidget(hide);connect(hide,&QPushButton::clicked,this,[this]{config.hide=!config.hide;prefs.setValue("hide",config.hide);refreshSettings();});
    layout->addWidget(label("Playlists M3U (nombre illimité, doublons éliminés automatiquement)",20,"#00E5FF"));
    auto addM=new QHBoxLayout;newM3u=new QLineEdit;newM3u->setPlaceholderText("Ajouter une source M3U (URL http/https)");auto addM3u=button("+ Ajouter M3U");addM->addWidget(newM3u,1);addM->addWidget(addM3u);layout->addLayout(addM);
    connect(addM3u,&QPushButton::clicked,this,[this]{addUrl(newM3u,config.m3uUrls,true);});connect(newM3u,&QLineEdit::returnPressed,this,[this]{addUrl(newM3u,config.m3uUrls,true);});
    auto presets=new QHBoxLayout;auto all=button(QString("Tout (%1 FR+EN+CA+US)").arg(defaultM3uUrls().size())),ca=button(QString("Canada + Français (%1)").arg(canadaFrenchM3uUrls().size())),light=button(QString("Léger (%1)").arg(lightNorthAmericaM3uUrls().size()));moreM3u=button("");
    for(auto b:{all,ca,light,moreM3u})presets->addWidget(b);layout->addLayout(presets);
    connect(all,&QPushButton::clicked,this,[this]{config.m3uUrls=defaultM3uUrls();note->setText("Toutes les sources par défaut restaurées.");persist();});
    connect(ca,&QPushButton::clicked,this,[this]{config.m3uUrls=canadaFrenchM3uUrls();note->setText("Sources Canada + Français sélectionnées.");persist();});
    connect(light,&QPushButton::clicked,this,[this]{config.m3uUrls=lightNorthAmericaM3uUrls();note->setText("Sources légères sélectionnées.");persist();});
    connect(moreM3u,&QPushButton::clicked,this,[this]{showAllM3u=!showAllM3u;refreshSettings();});
    auto m3uBox=new QWidget;m3uRows=new QVBoxLayout(m3uBox);m3uRows->setContentsMargins(0,0,0,0);m3uRows->setSpacing(6);layout->addWidget(m3uBox);
    layout->addWidget(label("Sources EPG / Horaire des émissions",20,"#00E5FF"));
    auto addE=new QHBoxLayout;newEpg=new QLineEdit;newEpg->setPlaceholderText("Ajouter une source EPG XMLTV (.xml ou .xml.gz)");auto addEpg=button("+ Ajouter EPG"),defEpg=button(QString("EPG par défaut (%1)").arg(defaultEpgUrls().size()));addE->addWidget(newEpg,1);addE->addWidget(addEpg);addE->addWidget(defEpg);layout->addLayout(addE);
    connect(addEpg,&QPushButton::clicked,this,[this]{addUrl(newEpg,config.epgUrls,false);});connect(newEpg,&QLineEdit::returnPressed,this,[this]{addUrl(newEpg,config.epgUrls,false);});
    connect(defEpg,&QPushButton::clicked,this,[this]{config.epgUrls=defaultEpgUrls();note->setText("Sources EPG par défaut restaurées.");persist();});
    auto epgBox=new QWidget;epgRows=new QVBoxLayout(epgBox);epgRows->setContentsMargins(0,0,0,0);epgRows->setSpacing(6);layout->addWidget(epgBox);
    layout->addWidget(label("Aperçu vidéo du guide",20,"#00E5FF"));
    auto previewRow=new QHBoxLayout;previewMute=button("");previewDown=button("Aperçu −10 %");previewUp=button("Aperçu +10 %");
    previewRow->addWidget(previewMute);previewRow->addWidget(previewDown);previewRow->addWidget(previewUp);previewRow->addStretch();layout->addLayout(previewRow);
    connect(previewMute,&QPushButton::clicked,this,[this]{config.previewMuted=!config.previewMuted;prefs.setValue("previewMuted",config.previewMuted);if(preview)preview->setMuted(config.previewMuted);refreshSettings();});
    connect(previewDown,&QPushButton::clicked,this,[this]{config.previewVolume=qBound(0,config.previewVolume-10,100);prefs.setValue("previewVolume",config.previewVolume);if(preview)preview->setVolume(config.previewVolume);refreshSettings();});
    connect(previewUp,&QPushButton::clicked,this,[this]{config.previewVolume=qBound(0,config.previewVolume+10,100);prefs.setValue("previewVolume",config.previewVolume);if(preview)preview->setVolume(config.previewVolume);refreshSettings();});
    layout->addWidget(label("Ce réglage s'applique uniquement à l'aperçu; la lecture plein écran garde le volume système.",12,"#94A3B8"));
    layout->addWidget(label("Enregistrement vidéo (MKV sans perte)",20,"#00E5FF"));
    recDirLabel=label("",13,"#E2E8F0");recDirLabel->setWordWrap(true);layout->addWidget(recDirLabel);
    auto recBtnRow=new QHBoxLayout;
    recBrowseBtn=button("📁 Choisir un dossier…");
    recOpenBtn=button("📂 Ouvrir le dossier");
    recDefaultBtn=button("↺ Dossier par défaut");
    recRefreshDrivesBtn=button("🔄 Actualiser les disques");
    recBtnRow->addWidget(recBrowseBtn);recBtnRow->addWidget(recOpenBtn);recBtnRow->addWidget(recDefaultBtn);recBtnRow->addWidget(recRefreshDrivesBtn);recBtnRow->addStretch();
    layout->addLayout(recBtnRow);
    connect(recBrowseBtn,&QPushButton::clicked,this,[this]{browseRecordingDirectory();});
    connect(recOpenBtn,&QPushButton::clicked,this,[this]{const QString dir=recordingDirectory();QDir().mkpath(dir);QDesktopServices::openUrl(QUrl::fromLocalFile(dir));});
    connect(recDefaultBtn,&QPushButton::clicked,this,[this]{setRecordingDirectory(QString());note->setText("Dossier d'enregistrement réinitialisé par défaut.");});
    connect(recRefreshDrivesBtn,&QPushButton::clicked,this,[this]{refreshRecordingDrives();note->setText("Liste des disques actualisée.");});
    layout->addWidget(label("Disques internes et externes détectés (clic pour enregistrer sur ce disque) :",12,"#CBD5E1"));
    auto drivesScroll=new QScrollArea;drivesScroll->setFixedHeight(46);drivesScroll->setWidgetResizable(true);drivesScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);drivesScroll->setFrameShape(QFrame::NoFrame);
    auto drivesBox=new QWidget;recDrivesLay=new QHBoxLayout(drivesBox);recDrivesLay->setContentsMargins(0,2,0,2);recDrivesLay->setSpacing(6);drivesScroll->setWidget(drivesBox);
    layout->addWidget(drivesScroll);
    layout->addWidget(label("Format ouvert Matroska (.mkv), sans DRM ni réencodage : qualité originale maximale (vidéo, audio, sous-titres), compatible Linux, Windows, macOS, VLC, MPV et Kodi.",12,"#94A3B8"));
    layout->addWidget(label("Fuseau horaire du guide",20,"#00E5FF"));
    auto tzRow=new QHBoxLayout; tzBox=new QComboBox; tzBox->setMinimumWidth(360); tzBox->setFocusPolicy(Qt::StrongFocus);
    struct TzOpt { QString id; QString label; };
    for (const auto& t : QList<TzOpt>{{"auto","Automatique (système)"},{"America/Toronto","Est (Canada) — America/Toronto (DST auto)"},{"America/New_York","Est (US) — America/New_York (DST auto)"},{"UTC-05:00","GMT-5 / Est fixe (UTC-05:00)"},{"America/Halifax","Atlantique — America/Halifax"},{"America/St_Johns","Terre-Neuve — America/St_Johns"},{"America/Winnipeg","Centre — America/Winnipeg"},{"America/Edmonton","Montagnes — America/Edmonton"},{"America/Vancouver","Pacifique — America/Vancouver"},{"UTC","UTC"},{"Europe/Paris","Europe/Paris"},{"Europe/London","Europe/London"}}) tzBox->addItem(t.label, t.id);
    tzRow->addWidget(label("Fuseau horaire :",15,"#F8FAFC")); tzRow->addWidget(tzBox,1); layout->addLayout(tzRow);
    connect(tzBox,QOverload<int>::of(&QComboBox::activated),this,[this]{config.timeZone=tzBox->currentData().toString();prefs.setValue("timeZone",config.timeZone);refresh();refreshSettings();note->setText("Fuseau horaire mis à jour.");});
    layout->addWidget(label("Les heures du guide sont affichées dans ce fuseau (pas l'heure d'origine du pays de la chaîne).",12,"#94A3B8"));
    layout->addWidget(label("Langue de l'application / App language",20,"#00E5FF"));
    auto langRow=new QHBoxLayout; appLangBox=new QComboBox; appLangBox->setMinimumWidth(260); appLangBox->setFocusPolicy(Qt::StrongFocus);
    appLangBox->addItem("Automatique (système / system)", "auto");
    appLangBox->addItem("English (default fallback)", "en");
    appLangBox->addItem("Français", "fr");
    langRow->addWidget(label("Langue / Language :",15,"#F8FAFC")); langRow->addWidget(appLangBox,1); layout->addLayout(langRow);
    connect(appLangBox,QOverload<int>::of(&QComboBox::activated),this,[this]{config.language=appLangBox->currentData().toString();prefs.setValue("language",config.language);refreshSettings();note->setText(appLang(config.language)=="fr"?"Langue mise à jour.":"Language updated.");});
    layout->addWidget(label("Automatique : utilise la langue du système; en cas de doute, l'anglais est utilisé.",12,"#94A3B8"));
    layout->addWidget(label("Sauvegarde et restauration",20,"#00E5FF"));
    auto backupRow=new QHBoxLayout;auto exp=button("Exporter sauvegarde"),imp=button("Importer sauvegarde");backupRow->addWidget(exp);backupRow->addWidget(imp);backupRow->addStretch();layout->addLayout(backupRow);
    layout->addWidget(label("Format texte compatible Android : sources, préférences, favoris et état de santé des flux.",12,"#94A3B8"));
    connect(exp,&QPushButton::clicked,this,[this]{
        auto path=QFileDialog::getSaveFileName(this,"Exporter la sauvegarde",QDir::homePath()+"/autoiptv-sauvegarde.txt","Fichiers texte (*.txt);;Tous les fichiers (*)");
        if(path.isEmpty())return;
        QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)){note->setText("Export impossible : "+file.errorString());return;}
        file.write(encodeBackup(config,store->channels(true)).toUtf8());
        if(file.commit())note->setText("Sauvegarde exportée.");else note->setText("Export impossible : "+file.errorString());
    });
    connect(imp,&QPushButton::clicked,this,[this]{
        auto path=QFileDialog::getOpenFileName(this,"Importer une sauvegarde",QDir::homePath(),"Fichiers texte (*.txt);;Tous les fichiers (*)");
        if(path.isEmpty())return;
        QFile file(path);if(!file.open(QIODevice::ReadOnly)){note->setText("Import impossible : "+file.errorString());return;}
        try{
            auto data=decodeBackup(QString::fromUtf8(file.readAll()));
            config.m3uUrls=data.config.m3uUrls;config.epgUrls=data.config.epgUrls;config.hide=data.config.hide;
            config.previewMuted=data.config.previewMuted;config.previewVolume=data.config.previewVolume;
            config.timeZone=data.config.timeZone.isEmpty()?"auto":data.config.timeZone;
            config.language=data.config.language.isEmpty()?"auto":data.config.language;
            prefs.setValue("m3uUrls",config.m3uUrls.join('\n'));prefs.setValue("epgUrls",config.epgUrls.join('\n'));prefs.setValue("hide",config.hide);
            prefs.setValue("previewMuted",config.previewMuted);prefs.setValue("previewVolume",config.previewVolume);
            prefs.setValue("timeZone",config.timeZone);prefs.setValue("language",config.language);
            if(preview){preview->setMuted(config.previewMuted);preview->setVolume(config.previewVolume);}
            store->applyBackupState(data.channels);
            note->setText("Sauvegarde importée : favoris, réglages et santé des chaînes restaurés.");
            refreshSettings();
            requestSync(true);
        }catch(const std::exception& e){note->setText("Import impossible : "+QString::fromUtf8(e.what()));}
    });
    layout->addWidget(label("Application",20,"#00E5FF"));layout->addWidget(label(QString("Version PC %1 • libmpv • Aucun compte • Aucune télémétrie").arg(QStringLiteral(AUTOIPTV_PC_VERSION)),14,"#94A3B8"));layout->addStretch();
}
void Window::refreshSettings(){
    int activeCount=store->channels().size(),hidden=store->hiddenCount();
    QStringList text{QString("%1 chaîne(s) actives • %2 masquée(s) • %3 source(s) M3U • %4 source(s) EPG").arg(activeCount).arg(hidden).arg(config.m3uUrls.size()).arg(config.epgUrls.size())};
    auto statuses=store->statuses();for(auto k:QStringList{"M3U"}+sources().replaceInStrings(QRegularExpression("^"),"EPG:")){QString info="jamais";for(auto& s:statuses)if(s.type==k){if(s.success)info=QDateTime::fromSecsSinceEpoch(s.success).toString("yyyy-MM-dd HH:mm");if(!s.error.isEmpty())info+=" • "+s.error;break;}text<<(k=="M3U"?"Playlists M3U":k)+" : "+info;}
    for(auto& s:statuses)if(s.type=="HEALTH"){QString info="jamais";if(s.success)info=QDateTime::fromSecsSinceEpoch(s.success).toString("yyyy-MM-dd HH:mm");if(!s.error.isEmpty())info+=" • "+s.error;text<<"Vérification des chaînes : "+info;}
    status->setText(text.join("\n"));force->setText(syncing?"Synchronisation en cours…":"Forcer la mise à jour maintenant");force->setEnabled(!syncing);hide->setText("Masquer les chaînes hors ligne : "+QString(config.hide?"OUI":"NON"));
    if(previewMute)previewMute->setText(config.previewMuted?"Son de l'aperçu : COUPÉ":QString("Son de l'aperçu : ACTIVÉ (%1 %)").arg(config.previewVolume));
    if(recDirLabel){
        const QString dir=recordingDirectory();
        QString probePath=dir;
        while(!probePath.isEmpty()&&!QFileInfo::exists(probePath)){
            QString parent=QFileInfo(probePath).dir().absolutePath();
            if(parent==probePath)break;
            probePath=parent;
        }
        QStorageInfo storage(probePath.isEmpty()?QDir::homePath():probePath);
        QString spaceInfo=(storage.isValid()&&storage.isReady())
            ?QString(" • %1 disponibles").arg(formatByteSize(storage.bytesAvailable()))
            :QString(" • Disque non monté ou indisponible");
        recDirLabel->setText(QString("Destination : %1%2").arg(QDir::toNativeSeparators(dir),spaceInfo));
    }
    refreshRecordingDrives();
    if(tzBox){ int i=tzBox->findData(config.timeZone); if(i<0) i=tzBox->findData("auto"); if(i>=0) tzBox->setCurrentIndex(i); }
    if(appLangBox){ int i=appLangBox->findData(config.language); if(i<0) i=appLangBox->findData("auto"); if(i>=0) appLangBox->setCurrentIndex(i); }
    auto addRows=[&](QVBoxLayout* lay,const QStringList& urls,int shown,bool isM3u){
        blank(lay);for(int i=0;i<shown&&i<urls.size();++i){auto url=urls[i];auto row=new QWidget;row->setStyleSheet("background:#101520;");auto h=new QHBoxLayout(row);h->setContentsMargins(10,6,10,6);
            auto l=label(QString("%1. %2").arg(i+1).arg(url),13);l->setTextInteractionFlags(Qt::NoTextInteraction);h->addWidget(l,1);
            if(urls.size()>1||!isM3u){auto b=button("Supprimer");h->addWidget(b);connect(b,&QPushButton::clicked,this,[this,url,isM3u]{(isM3u?config.m3uUrls:config.epgUrls).removeAll(url);note->setText("Source supprimée.");persist();});}
            lay->addWidget(row);}
        if(shown<urls.size())lay->addWidget(label(QString("… et %1 autre(s) source(s) active(s).").arg(urls.size()-shown),13,"#94A3B8"));};
    addRows(m3uRows,config.m3uUrls,showAllM3u?config.m3uUrls.size():10,true);addRows(epgRows,config.epgUrls,config.epgUrls.size(),false);
    moreM3u->setVisible(config.m3uUrls.size()>10);moreM3u->setText(showAllM3u?"Réduire la liste":QString("Voir les %1 sources").arg(config.m3uUrls.size()));
}
void Window::persist(){prefs.setValue("m3uUrls",config.m3uUrls.join('\n'));prefs.setValue("epgUrls",config.epgUrls.join('\n'));requestSync(true);refreshSettings();}
void Window::addUrl(QLineEdit* field,QStringList& target,bool front){
    auto c=field->text().trimmed();if(c.isEmpty()){note->setText("Entrez une URL à ajouter.");return;}
    QUrl u(c);if(!u.isValid()||u.host().isEmpty()||(u.scheme()!="https"&&u.scheme()!="http")){note->setText("URL HTTP ou HTTPS invalide");return;}
    auto canon=canonicalUrl(c);for(auto& e:target)if(canonicalUrl(e)==canon){note->setText("Cette source est déjà présente (doublon ignoré).");return;}
    if(front)target.prepend(c);else target.append(c);field->clear();note->setText("Source ajoutée, synchronisation lancée.");persist();
}
void Window::requestSync(bool forceAll){
    if(demo)return;if(syncing){pendingForce=pendingForce||forceAll;return;}auto stat=store->statuses();auto due=[&](QString k,qint64 interval){for(auto s:stat)if(s.type==k)return now()-s.success>=interval;return true;};
    bool p=forceAll||due("M3U",43200),e=forceAll;for(auto s:sources())e=e||due("EPG:"+s,86400);
    bool h=forceAll||due("HEALTH",21600);
    // Retry a failed background refresh no more than once per five minutes.
    static qint64 last=0;if(!forceAll&&now()-last<300)return;if(!p&&!e&&!h)return;last=now();syncing=true;refreshSettings();if(pages->currentWidget()==guidePage)refresh();
    auto cfg=config;QMetaObject::invokeMethod(worker,[w=worker,cfg,p,e,h]{w->synchronize(cfg,p,e,h);},Qt::QueuedConnection);
}
void Window::syncFinished(const QString& msg){syncing=false;refreshSettings();statusBar()->showMessage(msg,7000);if(pages->currentWidget()==guidePage)refresh();if(pendingForce){pendingForce=false;requestSync(true);}}
void Window::buildPlayer(){
    playerPage=new QWidget;pages->addWidget(playerPage);auto stack=new QStackedLayout(playerPage);stack->setStackingMode(QStackedLayout::StackAll);stack->setContentsMargins(0,0,0,0);player=new Player;stack->addWidget(player);
    auto overlay=new QWidget;overlay->setAttribute(Qt::WA_TranslucentBackground);overlay->setStyleSheet("background:transparent;");stack->addWidget(overlay);stack->setCurrentWidget(overlay);
    auto layout=new QVBoxLayout(overlay);layout->setContentsMargins(20,18,20,0);layout->setSpacing(8);
    // Top persistent status bar (timeshift / pause badge on left, messages center, REC badge on right)
    auto topBar=new QHBoxLayout;topBar->setSpacing(12);
    osdTimeshiftBadge=label("",13,"#FFFFFF");
    osdTimeshiftBadge->setStyleSheet("background:rgba(245,158,11,225);color:#070A0F;font-weight:800;padding:7px 14px;border-radius:14px;");
    osdTimeshiftBadge->setVisible(false);
    topBar->addWidget(osdTimeshiftBadge,0,Qt::AlignLeft|Qt::AlignTop);
    topBar->addStretch();
    auto centerMsgs=new QVBoxLayout;centerMsgs->setSpacing(6);
    message=label("",18);message->setStyleSheet("background:rgba(7,10,15,230);color:white;padding:12px 18px;border-radius:8px;border:1px solid rgba(255,255,255,30);");message->setVisible(false);
    osdToast=label("",14,"#00E5FF");osdToast->setStyleSheet("background:rgba(16,21,32,235);color:#00E5FF;font-weight:600;padding:10px 16px;border-radius:8px;border:1px solid rgba(0,229,255,90);");osdToast->setVisible(false);
    centerMsgs->addWidget(message,0,Qt::AlignHCenter);centerMsgs->addWidget(osdToast,0,Qt::AlignHCenter);
    topBar->addLayout(centerMsgs);
    topBar->addStretch();
    osdRecBadge=label("",13,"#FFFFFF");
    osdRecBadge->setStyleSheet("background:rgba(244,63,94,230);color:#FFFFFF;font-weight:800;padding:7px 14px;border-radius:14px;");
    osdRecBadge->setVisible(false);
    topBar->addWidget(osdRecBadge,0,Qt::AlignRight|Qt::AlignTop);
    layout->addLayout(topBar);
    // Clickable transparent area over video to toggle OSD / double-click fullscreen
    videoHitArea=new QWidget;videoHitArea->setAttribute(Qt::WA_TranslucentBackground);videoHitArea->setStyleSheet("background:transparent;");videoHitArea->installEventFilter(this);
    layout->addWidget(videoHitArea,1);
    // Bottom interactive OSD
    osd=new QWidget;osd->setStyleSheet("QWidget{background:rgba(16,21,29,240);border-top:1px solid rgba(255,255,255,26);} QLabel{background:transparent;border:0;}");
    auto box=new QVBoxLayout(osd);box->setContentsMargins(28,18,28,18);box->setSpacing(6);
    auto r=new QHBoxLayout;osdLogo=label("");osdLogo->setFixedSize(56,56);r->addWidget(osdLogo);osdName=label("",28,"#00E5FF");r->addWidget(osdName,1);box->addLayout(r);
    osdProgram=label("",20);box->addWidget(osdProgram);
    progress=new QProgressBar;progress->setRange(0,1000);progress->setTextVisible(false);box->addWidget(progress);
    osdTimes=label("",13,"#94A3B8");box->addWidget(osdTimes);
    osdNext=label("",14,"#94A3B8");box->addWidget(osdNext);
    auto ctrl=new QHBoxLayout;ctrl->setSpacing(8);
    auto mkOsdBtn=[&](const QString& text){auto b=button(text,osd);b->setFocusPolicy(Qt::NoFocus);return b;};
    osdPauseBtn=mkOsdBtn("⏸ Pause");
    osdBackBtn=mkOsdBtn("↺ −15 s");
    osdFwdBtn=mkOsdBtn("↻ +15 s");
    osdLiveBtn=mkOsdBtn("● Direct");
    osdRecBtn=mkOsdBtn("● Enregistrer");
    osdDestBtn=mkOsdBtn("📁 Dossier…");
    osdTracksBtn=mkOsdBtn("🔊 Pistes");
    osdGuideBtn=mkOsdBtn("← Guide");
    for(auto b:{osdPauseBtn,osdBackBtn,osdFwdBtn,osdLiveBtn,osdRecBtn,osdDestBtn,osdTracksBtn,osdGuideBtn})ctrl->addWidget(b);
    ctrl->addStretch();
    box->addLayout(ctrl);
    box->addWidget(label("Espace/P Pause live  •  ← / ] ±15 s  •  L Direct  •  K Enregistrer (.mkv)  •  ↑↓ Zapping  •  → Pistes  •  Échap Guide",12,"#94A3B8"));
    layout->addWidget(osd);
    connect(osdPauseBtn,&QPushButton::clicked,this,[this]{player->togglePause();showOsd();player->setFocus();});
    connect(osdBackBtn,&QPushButton::clicked,this,[this]{player->seekRelative(-15.0);showOsd();player->setFocus();});
    connect(osdFwdBtn,&QPushButton::clicked,this,[this]{player->seekRelative(15.0);showOsd();player->setFocus();});
    connect(osdLiveBtn,&QPushButton::clicked,this,[this]{player->jumpToLive();showOsd();player->setFocus();});
    connect(osdRecBtn,&QPushButton::clicked,this,[this]{toggleRecording();showOsd();player->setFocus();});
    connect(osdDestBtn,&QPushButton::clicked,this,[this]{chooseRecordingDestination(osdDestBtn);player->setFocus();});
    connect(osdTracksBtn,&QPushButton::clicked,this,[this]{tracks();});
    connect(osdGuideBtn,&QPushButton::clicked,this,[this]{leavePlayer();});
    osdTimer.setSingleShot(true);connect(&osdTimer,&QTimer::timeout,osd,&QWidget::hide);
    toastTimer.setSingleShot(true);connect(&toastTimer,&QTimer::timeout,osdToast,&QWidget::hide);
    connect(player,&Player::message,this,[this](const QString& s){message->setText(s);message->setVisible(!s.isEmpty());});
    connect(player,&Player::health,this,[this](const Channel& c,bool ok){if(ok)store->healthy(c);else store->fail(c);});
    connect(player,&Player::playbackStateChanged,this,&Window::updatePlayerHud);
    connect(player,&Player::recordingChanged,this,[this](bool,const QString&,const QString& statusMsg){updatePlayerHud();if(!statusMsg.isEmpty())showToast(statusMsg,5000);});
}
void Window::showToast(const QString& text,int ms){
    if(!osdToast)return;
    osdToast->setText(text);osdToast->setVisible(!text.isEmpty());
    if(!text.isEmpty())toastTimer.start(ms);
}
void Window::setRecordingDirectory(const QString& dir){
    config.recordingDir=dir.trimmed();
    prefs.setValue("recordingDir",config.recordingDir);
    refreshSettings();
    updatePlayerHud();
}
void Window::browseRecordingDirectory(const QString& startDir){
    const QString initial=startDir.isEmpty()?recordingDirectory():startDir;
    QString base=initial;
    if(!QFileInfo::exists(base))base=QDir::homePath();
    const QString chosen=QFileDialog::getExistingDirectory(this,"Choisir le dossier d'enregistrement vidéo",base,QFileDialog::ShowDirsOnly|QFileDialog::DontResolveSymlinks);
    if(chosen.isEmpty())return;
    setRecordingDirectory(chosen);
    if(pages->currentWidget()==settingsPage&&note)note->setText(QString("Destination d'enregistrement : %1").arg(QDir::toNativeSeparators(chosen)));
    else showToast(QString("Dossier d'enregistrement : %1").arg(QDir::toNativeSeparators(chosen)),4000);
}
static QString suggestedDirForVolume(const StorageVolume& v){
    const QString home=QDir::cleanPath(QDir::homePath());
    const QString root=QDir::cleanPath(v.rootPath);
    if(v.isRoot||home==root||home.startsWith(root+(root.endsWith('/')?"":"/")))return defaultRecordingDir();
    return QDir::cleanPath(QDir(root).filePath("AutoIPTV"));
}
void Window::refreshRecordingDrives(){
    if(!recDrivesLay)return;
    blank(recDrivesLay);
    const QString currentDir=QDir::cleanPath(recordingDirectory());
    const auto vols=availableStorageVolumes();
    if(vols.isEmpty()){
        recDrivesLay->addWidget(label("Aucun disque détecté.",12,"#94A3B8"));
        recDrivesLay->addStretch();
        return;
    }
    for(const auto& v:vols){
        const QString targetDir=suggestedDirForVolume(v);
        const QString icon=v.isRoot?QStringLiteral("💾"):QStringLiteral("🔌");
        const QString text=QString("%1 %2 • %3 libres").arg(icon,v.name,formatByteSize(v.bytesAvailable));
        auto b=button(text);
        b->setProperty("pill",true);
        b->setToolTip(QString("%1 (%2)").arg(QDir::toNativeSeparators(targetDir),formatByteSize(v.bytesAvailable)));
#ifdef Q_OS_WIN
        const bool isSelected=currentDir.compare(targetDir,Qt::CaseInsensitive)==0;
#else
        const bool isSelected=currentDir==targetDir;
#endif
        if(isSelected){b->setProperty("on",true);repolish(b);}
        connect(b,&QPushButton::clicked,this,[this,targetDir,v]{
            QString err;
            if(prepareWritableDirectory(targetDir,&err,nullptr)){
                setRecordingDirectory(targetDir);
                if(note)note->setText(QString("Disque sélectionné : %1 → %2").arg(v.name,QDir::toNativeSeparators(targetDir)));
            }else{
                browseRecordingDirectory(v.rootPath);
            }
        });
        recDrivesLay->addWidget(b);
    }
    recDrivesLay->addStretch();
}
void Window::chooseRecordingDestination(QWidget* anchor){
    if(player&&player->isRecording()){
        showToast("Arrêtez l'enregistrement en cours avant de changer de dossier.",3500);
        return;
    }
    QMenu menu(this);
    menu.setStyleSheet("QMenu{background:#101520;color:white;border:1px solid rgba(255,255,255,40);padding:6px;} QMenu::item{padding:7px 14px;} QMenu::item:selected{background:#0E3A44;}");
    auto curAct=menu.addAction(QString("Actuel : %1").arg(QDir::toNativeSeparators(recordingDirectory())));
    curAct->setEnabled(false);
    menu.addSeparator();
    auto browseAct=menu.addAction("📁 Parcourir un dossier… (Linux / Windows / macOS)");
    connect(browseAct,&QAction::triggered,this,[this]{browseRecordingDirectory();});
    auto defAct=menu.addAction(QString("↺ Dossier par défaut (%1)").arg(QDir::toNativeSeparators(defaultRecordingDir())));
    connect(defAct,&QAction::triggered,this,[this]{setRecordingDirectory(QString());showToast("Destination : dossier par défaut",3000);});
    const auto vols=availableStorageVolumes();
    if(!vols.isEmpty()){
        menu.addSeparator();
        auto hdr=menu.addAction("Disques internes et externes :");
        hdr->setEnabled(false);
        for(const auto& v:vols){
            const QString targetDir=suggestedDirForVolume(v);
            const QString icon=v.isRoot?QStringLiteral("💾"):QStringLiteral("🔌");
            auto act=menu.addAction(QString("%1 %2 (%3) — %4 libres").arg(icon,v.name,QDir::toNativeSeparators(v.rootPath),formatByteSize(v.bytesAvailable)));
            connect(act,&QAction::triggered,this,[this,targetDir,v]{
                QString err;
                if(prepareWritableDirectory(targetDir,&err,nullptr)){
                    setRecordingDirectory(targetDir);
                    showToast(QString("Destination : %1 (%2)").arg(v.name,QDir::toNativeSeparators(targetDir)),4000);
                }else{
                    browseRecordingDirectory(v.rootPath);
                }
            });
        }
    }
    const QPoint pos=anchor?anchor->mapToGlobal(QPoint(0,-menu.sizeHint().height()-6)):mapToGlobal(rect().center());
    menu.exec(pos);
    showOsd();
}
void Window::toggleRecording(){
    if(!player||!player->isLoaded()){
        showToast("Attendez le démarrage du flux pour enregistrer.",3000);
        return;
    }
    if(player->isRecording()){
        player->stopRecording();
        return;
    }
    QString programTitle;
    if(playIndex>=0&&playIndex<queue.size()){
        auto t=now();
        auto p=store->programs(queue[playIndex],t-3600,t+3600);
        if(auto cur=current(p,t))programTitle=cur->title;
    }
    QString err;
    if(!player->startRecording(recordingDirectory(),programTitle,&err)){
        showToast(err.isEmpty()?QStringLiteral("Impossible de démarrer l'enregistrement."):err,5000);
    }
}
void Window::updatePlayerHud(){
    if(!player)return;
    const bool loaded=player->isLoaded();
    const bool paused=player->isPaused();
    const bool delayed=player->isTimeshifted();
    const qint64 delaySec=qMax<qint64>(0,qRound64(player->liveDelaySeconds()));
    const bool rec=player->isRecording();
    if(osdTimeshiftBadge){
        if(paused){
            osdTimeshiftBadge->setText(QString("⏸ EN PAUSE  •  Décalage −%1").arg(formatDurationHms(delaySec)));
            osdTimeshiftBadge->setStyleSheet("background:rgba(245,158,11,235);color:#070A0F;font-weight:800;padding:7px 14px;border-radius:14px;");
            osdTimeshiftBadge->setVisible(true);
        }else if(delayed&&delaySec>=2){
            osdTimeshiftBadge->setText(QString("⏱ DIFFÉRÉ  −%1").arg(formatDurationHms(delaySec)));
            osdTimeshiftBadge->setStyleSheet("background:rgba(0,229,255,220);color:#070A0F;font-weight:800;padding:7px 14px;border-radius:14px;");
            osdTimeshiftBadge->setVisible(true);
        }else{
            osdTimeshiftBadge->setVisible(false);
        }
    }
    if(osdRecBadge){
        if(rec){
            const qint64 secs=player->recordingElapsedMs()/1000;
            const qint64 bytes=player->recordingBytes();
            osdRecBadge->setText(QString("● REC  %1  •  %2").arg(formatDurationHms(secs),formatByteSize(bytes)));
            osdRecBadge->setVisible(true);
        }else{
            osdRecBadge->setVisible(false);
        }
    }
    if(osdPauseBtn){
        osdPauseBtn->setEnabled(loaded);
        osdPauseBtn->setText(paused?QStringLiteral("▶ Reprendre"):QStringLiteral("⏸ Pause"));
        osdPauseBtn->setProperty("on",paused);repolish(osdPauseBtn);
    }
    if(osdBackBtn)osdBackBtn->setEnabled(loaded);
    if(osdFwdBtn)osdFwdBtn->setEnabled(loaded&&(delayed||paused));
    if(osdLiveBtn){
        osdLiveBtn->setEnabled(loaded&&(delayed||paused));
        osdLiveBtn->setText(delayed||paused?QString("● Direct (−%1)").arg(formatDurationHms(delaySec)):QStringLiteral("● Direct"));
        osdLiveBtn->setProperty("accent",delayed||paused);repolish(osdLiveBtn);
    }
    if(osdRecBtn){
        osdRecBtn->setEnabled(loaded||rec);
        osdRecBtn->setText(rec?QStringLiteral("■ Arrêter REC"):QStringLiteral("● Enregistrer"));
        osdRecBtn->setProperty("danger",rec);repolish(osdRecBtn);
    }
    if(osdDestBtn){
        osdDestBtn->setEnabled(!rec);
        osdDestBtn->setToolTip(QString("Destination : %1").arg(QDir::toNativeSeparators(recordingDirectory())));
    }
}
void Window::play(int row){
    if(row<0||row>=visible.size())return;stopPreview();queue=visible;playIndex=row;wasFullscreen=isFullScreen();pages->setCurrentWidget(playerPage);showFullScreen();player->setFocus();player->open(queue[row]);showOsd();
}
void Window::zap(int delta){if(queue.isEmpty())return;playIndex=(playIndex+delta+queue.size())%queue.size();player->open(queue[playIndex]);showOsd();}
void Window::leavePlayer(){player->stop();auto id=queue.value(playIndex).id;playIndex=-1;pages->setCurrentWidget(guidePage);if(!wasFullscreen)showNormal();refresh();for(int i=0;i<visible.size();++i)if(visible[i].id==id){list->setCurrentRow(i);break;}list->setFocus();}
void Window::showOsd(){updatePlayer();updatePlayerHud();osd->show();osdTimer.start(5000);}
void Window::updatePlayer(){
    if(playIndex<0||playIndex>=queue.size())return;auto c=queue[playIndex];for(auto& fresh:store->channels())if(fresh.id==c.id&&fresh.url==c.url){c=fresh;break;}
    auto t=now();auto p=store->programs(c,t-3600,t+7200);auto cur=current(p,t);auto n=next(p,t);osdName->setText(c.name);auto pix=logo(c.logo);osdLogo->setPixmap(pix.scaled(60,60,Qt::KeepAspectRatio,Qt::SmoothTransformation));osdLogo->setVisible(!pix.isNull());osdProgram->setText(cur?cur->title:"Programme non disponible");osdNext->setText("À suivre : "+titleOf(n));progress->setVisible(cur);osdTimes->setVisible(cur);if(cur){progress->setValue(qBound(0,int(double(t-cur->start)*1000/(cur->end-cur->start)),1000));osdTimes->setText(timeAt(cur->start,config.timeZone)+" – "+timeAt(cur->end,config.timeZone));}
}
void Window::tracks(){
    QMenu menu(this);auto audio=menu.addMenu("Audio"),sub=menu.addMenu("Sous-titres");auto off=sub->addAction("Désactivés");connect(off,&QAction::triggered,this,[this]{player->selectTrack("sub",-1);});for(auto& t:player->tracks()){auto act=(t.type=="audio"?audio:sub)->addAction(t.label);act->setCheckable(true);act->setChecked(t.selected);connect(act,&QAction::triggered,this,[this,t]{player->selectTrack(t.type,t.id);});}menu.exec(mapToGlobal(rect().center()));showOsd();
}
QPixmap Window::logo(const QString& url){
    if(url.isEmpty()||demo)return {};if(logoCache.contains(url))return logoCache[url];if(pendingLogos.contains(url)||pendingLogos.size()>=12)return {};
    QUrl u(url);if(!u.isValid()||(u.scheme()!="http"&&u.scheme()!="https"))return {};pendingLogos.insert(url);QNetworkRequest req(u);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute,false);
    req.setRawHeader("User-Agent","AutoIPTV-PC/1.0");
    auto r=logos.get(req);
    QTimer::singleShot(5000, r, [r](){ if(r && !r->isFinished()) r->abort(); });
    connect(r,&QNetworkReply::downloadProgress,this,[r](qint64 got,qint64 total){
        if((got>1024*1024||total>1024*1024) && r && !r->isFinished()) QMetaObject::invokeMethod(r, [r](){ if(r && !r->isFinished()) r->abort(); }, Qt::QueuedConnection);
    });
    connect(r,&QNetworkReply::finished,this,[this,r,url]{
        QPixmap pix;
        if(r->error()==QNetworkReply::NoError){
            auto data=r->readAll();QBuffer b(&data);b.open(QIODevice::ReadOnly);QImageReader reader(&b);auto sz=reader.size();
            if(sz.isValid()&&sz.width()<=4096&&sz.height()<=4096){sz.scale(64,64,Qt::KeepAspectRatio);reader.setScaledSize(sz);pix=QPixmap::fromImage(reader.read());}
        }
        if(logoCache.size()>500)logoCache.clear();
        logoCache[url]=pix;pendingLogos.remove(url);r->deleteLater();list->viewport()->update();if(pages->currentWidget()==guidePage)updateDetail();
        if(playIndex>=0&&osd->isVisible())updatePlayer();
    });return {};
}
bool Window::eventFilter(QObject* obj,QEvent* ev){
    if(obj==videoHitArea&&pages->currentWidget()==playerPage){
        if(ev->type()==QEvent::MouseButtonPress){if(osd->isVisible())osd->hide();else showOsd();player->setFocus();return true;}
        if(ev->type()==QEvent::MouseButtonDblClick){isFullScreen()?showNormal():showFullScreen();player->setFocus();return true;}
    }
    if(ev->type()==QEvent::MouseButtonPress&&obj==list->viewport()){auto m=static_cast<QMouseEvent*>(ev);if(m->position().x()>=CH_COL){selMid=timelineStart()+qint64((m->position().x()-CH_COL+hx)/PX_PER_MIN*60);QTimer::singleShot(0,this,[this]{updateDetail();list->viewport()->update();});}}
    if(ev->type()==QEvent::Wheel&&obj==list->viewport()){auto we=static_cast<QWheelEvent*>(ev);if((we->modifiers()&Qt::ShiftModifier)||we->angleDelta().x()!=0){setScrollX(hx-(we->angleDelta().x()?we->angleDelta().x():we->angleDelta().y())/2);return true;}}
    if(ev->type()!=QEvent::KeyPress&&ev->type()!=QEvent::KeyRelease)return QMainWindow::eventFilter(obj,ev);auto k=static_cast<QKeyEvent*>(ev);bool down=ev->type()==QEvent::KeyPress;int key=k->key();
    if(pages->currentWidget()==playerPage&&!QApplication::activePopupWidget()){
        if(!down||k->isAutoRepeat())return true;
        if(key==Qt::Key_Up)zap(-1);
        else if(key==Qt::Key_Down)zap(1);
        else if(key==Qt::Key_Escape||key==Qt::Key_Backspace||key==Qt::Key_Back)leavePlayer();
        else if(key==Qt::Key_Space||key==Qt::Key_P||key==Qt::Key_MediaPlay||key==Qt::Key_MediaPause||key==Qt::Key_MediaTogglePlayPause){player->togglePause();showOsd();}
        else if(key==Qt::Key_L){player->jumpToLive();showOsd();}
        else if(key==Qt::Key_Left||key==Qt::Key_BracketLeft){player->seekRelative(-15.0);showOsd();}
        else if(key==Qt::Key_BracketRight||(key==Qt::Key_Right&&(k->modifiers()&Qt::ShiftModifier))){player->seekRelative(15.0);showOsd();}
        else if(key==Qt::Key_K||key==Qt::Key_MediaRecord){toggleRecording();showOsd();}
        else if(key==Qt::Key_Right||key==Qt::Key_I||key==Qt::Key_Menu)tracks();
        else if(key==Qt::Key_F){store->favorite(queue[playIndex].id);showOsd();}
        else if(key==Qt::Key_R){player->open(queue[playIndex]);showOsd();}
        else if(key==Qt::Key_Return||key==Qt::Key_Enter)showOsd();
        else return false;
        return true;
    }
    if(down&&key==Qt::Key_F11){isFullScreen()?showNormal():showFullScreen();return true;}
    if(down&&key==Qt::Key_Slash&&pages->currentWidget()==guidePage&&!qobject_cast<QLineEdit*>(obj)){search->setFocus();return true;}
    if(down&&(key==Qt::Key_Escape||key==Qt::Key_Back)){if(pages->currentWidget()==settingsPage){pages->setCurrentWidget(guidePage);refresh();return true;}if(!language.isEmpty()||!country.isEmpty()||!category.isEmpty()||onlyGuide||!search->text().isEmpty()){language.clear();country.clear();category.clear();onlyGuide=false;search->clear();refresh();list->setFocus();return true;}}
    if(pages->currentWidget()==guidePage&&obj==list){
        if(key==Qt::Key_Return||key==Qt::Key_Enter||key==Qt::Key_Select){if(down&&!k->isAutoRepeat())pressTimer.start();if(!down&&!k->isAutoRepeat()){if(pressTimer.isValid()&&pressTimer.elapsed()>=650&&!visible.isEmpty())toggleFavorite(list->currentRow());else play(list->currentRow());}return true;}
        if(down&&key==Qt::Key_F){toggleFavorite(list->currentRow());return true;}
        if(down&&(key==Qt::Key_Left||key==Qt::Key_Right)){int row=list->currentRow();auto cur=selectedProgram(row);if(cur){const Programs& pl=schedules[row];int idx=int(cur-pl.constData());int ni=qBound(0,idx+(key==Qt::Key_Right?1:-1),int(pl.size())-1);selMid=(pl[ni].start+pl[ni].end)/2;ensureVisible(pl[ni]);updateDetail();list->viewport()->update();}return true;}
    }
    if(down&&qobject_cast<QLineEdit*>(obj)&&(key==Qt::Key_Up||key==Qt::Key_Down)){if(obj==search&&key==Qt::Key_Down)list->setFocus();else focusNextPrevChild(key==Qt::Key_Down);return true;}
    if(down&&qobject_cast<QPushButton*>(obj)){if(key==Qt::Key_Up||key==Qt::Key_Down||key==Qt::Key_Left||key==Qt::Key_Right){focusNextPrevChild(key==Qt::Key_Down||key==Qt::Key_Right);return true;}if(key==Qt::Key_Return||key==Qt::Key_Enter||key==Qt::Key_Select){qobject_cast<QPushButton*>(obj)->click();return true;}}
    return QMainWindow::eventFilter(obj,ev);
}
