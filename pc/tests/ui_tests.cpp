#include "../src/window.h"
#include <QtTest>
class UiTests:public QObject{
    Q_OBJECT
    QPushButton* findButton(Window& w,const QString& text){for(auto b:w.findChildren<QPushButton*>())if(b->text()==text)return b;return nullptr;}
private slots:
    void screenshot(){
        auto out=qEnvironmentVariable("AUTOIPTV_SHOT");if(out.isEmpty())QSKIP("AUTOIPTV_SHOT non défini");
        QTemporaryDir temp;auto path=temp.filePath("shot.db");Store store(path);QList<Channel> chs;
        const char* names[]={"ICI Radio-Canada Télé","TVA","Noovo","Télé-Québec","RDS","TVA Sports","Canal D","Historia","Télétoon","France 2","Arte","CNN"};
        const char* cats[]={"General","General","General","General","Sports","Sports","Documentary","Documentary","Kids","General","Culture","News"};
        for(int i=0;i<12;++i){Channel c;c.id=QString::number(i);c.name=names[i];c.tvg=QString("ch%1").arg(i);c.category=cats[i];c.url=QString("https://example.invalid/%1").arg(i);c.country=i<9?"Canada":"France";c.language="Français";if(i==11){c.language="Anglais";c.country="États-Unis";}c.favorite=i==0;chs<<c;}
        store.replacePlaylist(chs,{});
        qint64 t=QDateTime::currentSecsSinceEpoch();qint64 base=t/1800*1800-2*3600;QString xml="<tv>";const char* titles[]={"Le Téléjournal","Tout le monde en parle","Infoman","La Facture","Découverte","Planète Terre III"};
        for(int i=0;i<12;++i){xml+=QString("<channel id='ch%1'><display-name>%2</display-name></channel>").arg(i).arg(names[i]);qint64 cur=base;int k=0;int durs[]={30,60,90,45,60,120};while(cur<base+8*3600){int d=durs[(i+k)%6]*60;auto fmt=[](qint64 x){return QDateTime::fromSecsSinceEpoch(x,QTimeZone(0)).toString("yyyyMMddHHmmss")+" +0000";};xml+=QString("<programme channel='ch%1' start='%2' stop='%3'><title>%4</title><desc>Toute l'actualité et les grands reportages analysés par nos journalistes sur le terrain, avec des invités et des chroniques.</desc></programme>").arg(i).arg(fmt(cur)).arg(fmt(cur+d)).arg(titles[(i+k)%6]);cur+=d;++k;}}
        xml+="</tv>";QByteArray x=xml.toUtf8();QBuffer b(&x);b.open(QIODevice::ReadOnly);store.ingestEpg(b,"CA",{"CA"},t);
        QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        Window w(path,true);w.resize(1440,810);w.show();QTest::qWait(300);auto list=w.findChild<QListWidget*>();list->setCurrentRow(1);QTest::qWait(100);w.grab().save(out);
    }
    void navigation(){
        QTemporaryDir temp;auto path=temp.filePath("test.db");Store store(path);
        Channel a;a.id="a";a.name="Alpha TV";a.category="Info";a.url="https://example.invalid/a";a.favorite=true;
        Channel b=a;b.id="b";b.name="Beta TV";b.category="Culture";b.favorite=false;
        Channel c=b;c.id="c";c.name="Charlie";c.failures=2;store.replacePlaylist({a,b,c},{});store.fail(c);store.fail(c);
        QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        Window w(path,true);w.show();QTest::qWait(50);auto list=w.findChild<QListWidget*>();QVERIFY(list);QCOMPARE(list->count(),2);
        auto byKey=[&](const QString& key){for(auto b:w.findChildren<QPushButton*>())if(b->property("key").toString()==key)return b;return static_cast<QPushButton*>(nullptr);};
        auto fav=byKey("★ Favoris");QVERIFY(fav);QTest::mouseClick(fav,Qt::LeftButton);QCOMPARE(list->count(),1);QCOMPARE(list->item(0)->text(),"Alpha TV");
        list->setFocus();QTest::keyClick(list,Qt::Key_F);QCOMPARE(list->count(),0);
        auto culture=byKey("Culture");QVERIFY(culture);QTest::mouseClick(culture,Qt::LeftButton);QCOMPARE(list->count(),1);QCOMPARE(list->item(0)->text(),"Beta TV");
        auto clear=findButton(w,"✕ Réinitialiser");QVERIFY(clear);QTest::mouseClick(clear,Qt::LeftButton);QCOMPARE(list->count(),2);
        QLineEdit* search=nullptr;for(auto f:w.findChildren<QLineEdit*>())if(f->placeholderText().contains("Chaîne, pays"))search=f;QVERIFY(search);QTest::keyClicks(search,"Alpha");QCOMPARE(list->count(),1);QCOMPARE(list->item(0)->text(),"Alpha TV");search->clear();QCOMPARE(list->count(),2);
        auto settings=findButton(w,"⚙ Sources M3U / Paramètres");QVERIFY(settings);QTest::mouseClick(settings,Qt::LeftButton);auto toggle=findButton(w,"Masquer les chaînes hors ligne : OUI");QVERIFY(toggle);QTest::mouseClick(toggle,Qt::LeftButton);QVERIFY(findButton(w,"Masquer les chaînes hors ligne : NON"));auto reset=findButton(w,"Réinitialiser les chaînes masquées");QVERIFY(reset);QTest::mouseClick(reset,Qt::LeftButton);
        auto mute=findButton(w,"Son de l'aperçu : ACTIVÉ (50 %)");QVERIFY(mute);QTest::mouseClick(mute,Qt::LeftButton);auto muted=findButton(w,"Son de l'aperçu : COUPÉ");QVERIFY(muted);QTest::mouseClick(muted,Qt::LeftButton);QVERIFY(findButton(w,"Son de l'aperçu : ACTIVÉ (50 %)"));auto plus=findButton(w,"Aperçu +10 %");QVERIFY(plus);QTest::mouseClick(plus,Qt::LeftButton);QVERIFY(findButton(w,"Son de l'aperçu : ACTIVÉ (60 %)"));
        auto back=findButton(w,"← Guide");QVERIFY(back);QTest::mouseClick(back,Qt::LeftButton);QCOMPARE(list->count(),3);QCOMPARE(list->item(2)->text(),"Charlie");
    }
    void searchAccentsAndPrograms(){
        QTemporaryDir temp;auto path=temp.filePath("search.db");Store store(path);
        Channel c;c.id="q";c.name="Télé Québec";c.tvg="qc";c.category="Info";c.url="https://example.invalid/q";store.replacePlaylist({c},{});
        qint64 t=QDateTime::currentSecsSinceEpoch();qint64 start=t/1800*1800-600,end=start+3600;
        auto fmt=[](qint64 x){return QDateTime::fromSecsSinceEpoch(x,QTimeZone(0)).toString("yyyyMMddHHmmss")+" +0000";};
        QString xml=QString("<tv><channel id='qc'><display-name>Télé Québec</display-name></channel><programme channel='qc' start='%1' stop='%2'><title>Émission d'été</title><desc>Cuisine et voyage</desc></programme></tv>").arg(fmt(start),fmt(end));
        QByteArray x=xml.toUtf8();QBuffer b(&x);b.open(QIODevice::ReadOnly);store.ingestEpg(b,"CA",{"CA"},t);
        QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        Window w(path,true);w.show();QTest::qWait(50);auto list=w.findChild<QListWidget*>();QVERIFY(list);QCOMPARE(list->count(),1);
        QLineEdit* search=nullptr;for(auto f:w.findChildren<QLineEdit*>())if(f->placeholderText().contains("Chaîne, pays"))search=f;QVERIFY(search);
        search->setText("tele");QCOMPARE(list->count(),1);
        search->setText("emission");QCOMPARE(list->count(),1);
        search->setText("voyage");QCOMPARE(list->count(),1);
        search->setText("introuvable");QCOMPARE(list->count(),0);
    }
    void recordingDestinationAndPlayerControls(){
        QTemporaryDir temp, customRecDir;
        QVERIFY(temp.isValid() && customRecDir.isValid());
        auto path=temp.filePath("rec_ui.db");Store store(path);
        Channel a;a.id="a";a.name="Alpha TV";a.category="Info";a.url="https://example.invalid/a";
        store.replacePlaylist({a},{});
        QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        Window w(path,true);w.show();QTest::qWait(50);
        // Open settings and verify recording destination controls exist
        auto settings=findButton(w,"⚙ Sources M3U / Paramètres");QVERIFY(settings);
        QTest::mouseClick(settings,Qt::LeftButton);
        QVERIFY(findButton(w,"📁 Choisir un dossier…"));
        QVERIFY(findButton(w,"📂 Ouvrir le dossier"));
        QVERIFY(findButton(w,"↺ Dossier par défaut"));
        QVERIFY(findButton(w,"🔄 Actualiser les disques"));
        // Verify custom recording directory persists
        w.setRecordingDirectory(customRecDir.path());
        QCOMPARE(w.recordingDirectory(), customRecDir.path());
        auto resetBtn=findButton(w,"↺ Dossier par défaut");QVERIFY(resetBtn);
        QTest::mouseClick(resetBtn,Qt::LeftButton);
        QCOMPARE(w.recordingDirectory(), defaultRecordingDir());
        // Verify player OSD exposes pause/timeshift and recording controls
        QVERIFY(findButton(w,"⏸ Pause"));
        QVERIFY(findButton(w,"↺ −15 s"));
        QVERIFY(findButton(w,"↻ +15 s"));
        QVERIFY(findButton(w,"● Direct"));
        QVERIFY(findButton(w,"● Enregistrer"));
        QVERIFY(findButton(w,"📁 Dossier…"));
    }
};
QTEST_MAIN(UiTests)
#include "ui_tests.moc"
