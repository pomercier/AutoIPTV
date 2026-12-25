#include "../src/player.h"
#include <QtTest>
#include <QProcess>
#include <clocale>
#include <cstring>

class PlayerTests : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    QString mp4, hls, ts, dash;
    static bool encode(const QStringList& args){
        QProcess ff;ff.start("ffmpeg",QStringList{"-hide_banner","-loglevel","error","-y"}+args);
        if(!ff.waitForFinished(30000)){ff.kill();ff.waitForFinished();return false;}
        if(ff.exitCode()!=0)qWarning()<<ff.readAllStandardError();return ff.exitCode()==0;
    }
    Channel sample(const QString& name,const QString& path){Channel c;c.id=name;c.name=name;c.url=path;return c;}
private slots:
    void initTestCase(){
        QVERIFY(tmp.isValid());mp4=tmp.filePath("test.mp4");hls=tmp.filePath("live.m3u8");ts=tmp.filePath("test.ts");dash=tmp.filePath("manifest.mpd");
        QVERIFY(encode({"-f","lavfi","-i","testsrc2=size=320x180:rate=25","-f","lavfi","-i","sine=frequency=440:sample_rate=48000","-t","12","-c:v","libx264","-threads","2","-preset","ultrafast","-g","25","-pix_fmt","yuv420p","-c:a","aac",mp4}));
        QVERIFY(encode({"-i",mp4,"-c","copy","-f","hls","-hls_time","1","-hls_list_size","0",hls}));
        QVERIFY(encode({"-i",mp4,"-c","copy","-f","mpegts",ts}));
        QVERIFY(encode({"-i",mp4,"-c","copy","-f","dash","-seg_duration","1",dash}));
    }
    void frenchNumericLocale(){
        // Reproduce precisely the previous mpv_create() failure in French Canada.
        const char* locale=std::setlocale(LC_NUMERIC,"fr_CA.utf8");
        if(!locale)locale=std::setlocale(LC_NUMERIC,"fr_CA.UTF-8");
        if(!locale)QSKIP("Locale fr_CA.UTF-8 indisponible sur cet environnement");
        QCOMPARE(QString::fromLatin1(std::localeconv()->decimal_point),QString(","));
        Player p(nullptr,true);p.resize(640,360);p.show();
        int frames=0;QString message;QList<bool> health;
        connect(&p,&Player::videoFrame,this,[&]{++frames;});
        connect(&p,&Player::message,this,[&](QString value){message=value;});
        connect(&p,&Player::health,this,[&](Channel,bool ok){health<<ok;});
        p.open(sample("fr_CA",mp4));
        QCOMPARE(QString::fromLatin1(std::setlocale(LC_NUMERIC,nullptr)),QString("C"));
        QTRY_VERIFY_WITH_TIMEOUT(frames>=5&&message.isEmpty(),7500);
        QVERIFY(!health.contains(false));p.stop();
    }
    void actualFramesAndHealth(){
        Player p(nullptr,true);p.resize(640,360);p.show();
        QString message="";QList<bool> health;int frames=0;
        connect(&p,&Player::message,this,[&](QString s){message=s;});
        connect(&p,&Player::health,this,[&](Channel,bool success){health<<success;});
        connect(&p,&Player::videoFrame,this,[&]{++frames;});
        p.open(sample("MP4",mp4));
        QTRY_VERIFY_WITH_TIMEOUT(frames>=5,7500);
        QTRY_VERIFY_WITH_TIMEOUT(message.isEmpty(),7500);
        QCOMPARE(p.rendererName(),QString("software"));
        auto image=p.grab().toImage();QVERIFY(!image.isNull());int nonBlack=0;
        for(int y=0;y<image.height();y+=10)for(int x=0;x<image.width();x+=10){auto rgb=image.pixelColor(x,y);if(rgb.red()>30||rgb.green()>30||rgb.blue()>30)++nonBlack;}
        QVERIFY2(nonBlack>100,"Decoded video surface must contain image data");
        QTRY_VERIFY_WITH_TIMEOUT(health.contains(true),7000);QVERIFY(!health.contains(false));
        const auto tracks=p.tracks();QVERIFY(std::any_of(tracks.begin(),tracks.end(),[](const Track& t){return t.type=="audio";})); // audio track exposed
        p.stop();
    }
    void hlsAndRapidZapRecovery(){
        Player p(nullptr,true);p.resize(640,360);p.show();int frames=0;QString message;QStringList failed;
        connect(&p,&Player::videoFrame,this,[&]{++frames;});connect(&p,&Player::message,this,[&](QString s){message=s;});
        connect(&p,&Player::health,this,[&](Channel c,bool success){if(!success)failed<<c.id;});
        p.open(sample("HLS",hls));QTRY_VERIFY_WITH_TIMEOUT(frames>=5&&message.isEmpty(),7500);
        int previous=frames;p.open(sample("TS",ts));QTRY_VERIFY_WITH_TIMEOUT(frames>previous+5&&message.isEmpty(),7500);
        previous=frames;p.open(sample("DASH",dash));QTRY_VERIFY_WITH_TIMEOUT(frames>previous+5&&message.isEmpty(),7500);
        p.open(sample("bad",tmp.filePath("missing.ts")));QTRY_VERIFY_WITH_TIMEOUT(failed.contains("bad"),9000);
        int before=frames;p.open(sample("MP4",mp4));p.open(sample("TS",ts));p.open(sample("HLS",hls));
        QTRY_VERIFY_WITH_TIMEOUT(frames>before+5&&message.isEmpty(),7500);
        QCOMPARE(failed,QStringList{"bad"});p.stop();
    }
};
QTEST_MAIN(PlayerTests)
#include "player_tests.moc"
