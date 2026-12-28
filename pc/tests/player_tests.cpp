#include "../src/player.h"
#include <QtTest>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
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
    static QString ffprobeSummary(const QString& path){
        QProcess fp;fp.start("ffprobe",{"-v","error","-show_entries","format=format_name,duration:stream=codec_type,codec_name","-of","compact",path});
        if(!fp.waitForFinished(10000)||fp.exitCode()!=0)return {};
        return QString::fromUtf8(fp.readAllStandardOutput());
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
    void liveTimeshiftPauseResumeAndRecord(){
        // Real-time sliding-window live HLS server keeping only 3s of segments on disk!
        // Pausing for 4.5s proves disk-backed timeshift survives server segment eviction
        // and continues playing endlessly in delay, AND records lossless .mkv from on-screen position.
        QTemporaryDir liveDir, recDir;
        QVERIFY(liveDir.isValid() && recDir.isValid());
        const QString hlsPath = liveDir.filePath("live.m3u8");
        // Write an adaptive multi-variant HLS master playlist (simulating real IPTV channels
        // with low + high variants + closed-caption manifest) pointing to live.m3u8 as highest variant.
        {
            QFile master(liveDir.filePath("master.m3u8"));
            QVERIFY(master.open(QIODevice::WriteOnly));
            master.write(
                "#EXTM3U\n"
                "#EXT-X-VERSION:3\n"
                "#EXT-X-MEDIA:TYPE=CLOSED-CAPTIONS,GROUP-ID=\"cc\",NAME=\"CC\",INSTREAM-ID=\"CC1\"\n"
                "#EXT-X-STREAM-INF:BANDWIDTH=500000,RESOLUTION=320x180\n"
                "unused_low.m3u8\n"
                "#EXT-X-STREAM-INF:BANDWIDTH=3000000,RESOLUTION=1280x720\n"
                "live.m3u8\n");
            master.close();
        }
        QProcess liveGen;
        liveGen.start("ffmpeg", {
            "-hide_banner", "-loglevel", "error", "-re",
            "-f", "lavfi", "-i", "testsrc2=size=320x180:rate=25",
            "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000",
            "-t", "22",
            "-c:v", "libx264", "-threads", "2", "-preset", "ultrafast", "-g", "25", "-pix_fmt", "yuv420p",
            "-c:a", "aac",
            "-f", "hls", "-hls_time", "1", "-hls_list_size", "3",
            "-hls_flags", "delete_segments+append_list",
            hlsPath
        });
        QVERIFY(liveGen.waitForStarted(5000));

        QTcpServer srv;
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));
        connect(&srv, &QTcpServer::newConnection, this, [&]{
            while(auto* sock = srv.nextPendingConnection()){
                connect(sock, &QTcpSocket::readyRead, sock, [sock, &liveDir]{
                    const QByteArray req = sock->readAll();
                    const int sp1 = req.indexOf(' '), sp2 = req.indexOf(' ', sp1 + 1);
                    QString rel = (sp1 > 0 && sp2 > sp1) ? QString::fromLatin1(req.mid(sp1 + 1, sp2 - sp1 - 1)) : QString("/");
                    if(rel.startsWith('/')) rel.remove(0, 1);
                    QFile f(liveDir.filePath(rel));
                    if(!rel.contains("..") && f.open(QIODevice::ReadOnly)){
                        const QByteArray data = f.readAll();
                        const QByteArray ct = rel.endsWith(".m3u8") ? "application/vnd.apple.mpegurl" : "video/mp2t";
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: " + ct + "\r\nContent-Length: " + QByteArray::number(data.size()) + "\r\nConnection: close\r\n\r\n" + data);
                    }else{
                        sock->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    }
                    sock->disconnectFromHost();
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });

        // Wait until live HLS has at least 2 segments
        QTRY_VERIFY_WITH_TIMEOUT([&]{
            QFile f(hlsPath);
            if(!f.open(QIODevice::ReadOnly)) return false;
            return f.readAll().count(".ts") >= 2;
        }(), 8000);

        Player p(nullptr, true, true);
        p.resize(640, 360);
        p.show();
        int frames = 0; QString msg;
        connect(&p, &Player::videoFrame, this, [&]{ ++frames; });
        connect(&p, &Player::message, this, [&](QString s){ msg = s; });

        p.open(sample("LiveHLS", QString("http://127.0.0.1:%1/master.m3u8").arg(srv.serverPort())));
        QTRY_VERIFY_WITH_TIMEOUT(frames >= 5 && msg.isEmpty() && p.isLoaded(), 8000);

        // Pause for 4.5s (> 3s server sliding window!)
        p.togglePause();
        QVERIFY(p.isPaused());
        QVERIFY(p.isTimeshifted());
        QTest::qWait(4500);
        QVERIFY2(p.liveDelaySeconds() >= 3.5, qPrintable(QString("Expected delay >= 3.5s, got %1").arg(p.liveDelaySeconds())));

        // Resume and verify continuous delayed playback without losing segments!
        const int framesAtResume = frames;
        p.togglePause();
        QVERIFY(!p.isPaused());
        QTRY_VERIFY_WITH_TIMEOUT(frames > framesAtResume + 15, 4000);
        QVERIFY(p.isTimeshifted());
        QVERIFY2(p.liveDelaySeconds() >= 3.0, qPrintable(QString("Expected sustained delay >= 3.0s, got %1").arg(p.liveDelaySeconds())));

        // Start recording what we see on screen (while timeshifted!) to a custom directory
        QString recErr;
        QVERIFY2(p.startRecording(recDir.path(), "Journal Direct", &recErr), qPrintable(recErr));
        QVERIFY(p.isRecording());
        const QString recFile = p.recordingPath();
        QVERIFY(recFile.endsWith(".mkv"));
        QVERIFY(recFile.startsWith(recDir.path()));

        QTest::qWait(3000);
        p.stopRecording();
        QVERIFY(!p.isRecording());
        QVERIFY(QFileInfo(recFile).exists());
        QVERIFY2(QFileInfo(recFile).size() > 10000, "Recorded MKV file must contain real media data");
        const QString probe = ffprobeSummary(recFile);
        QVERIFY2(probe.contains("matroska"), qPrintable(probe));
        QVERIFY2(probe.contains("codec_name=h264"), qPrintable(probe));
        QVERIFY2(probe.contains("codec_name=aac"), qPrintable(probe));

        // Jump back to Live edge
        p.jumpToLive();
        QVERIFY(!p.isPaused());
        QVERIFY(!p.isTimeshifted());
        QCOMPARE(p.liveDelaySeconds(), 0.0);

        p.stop();
        liveGen.terminate();
        liveGen.waitForFinished(3000);
    }
    void recordAllSourceFormatsToMkv(){
        QTemporaryDir recDir;
        QVERIFY(recDir.isValid());
        Player p(nullptr, true, true);
        p.resize(640, 360);
        p.show();
        int frames = 0;
        connect(&p, &Player::videoFrame, this, [&]{ ++frames; });

        const QList<QPair<QString, QString>> sources = {
            {"HLS_Source", hls},
            {"TS_Source", ts},
            {"DASH_Source", dash},
            {"MP4_Source", mp4}
        };
        for(const auto& item : sources){
            frames = 0;
            p.open(sample(item.first, item.second));
            QTRY_VERIFY_WITH_TIMEOUT(frames >= 5 && p.isLoaded(), 7500);
            QString err;
            QVERIFY2(p.startRecording(recDir.path(), "", &err), qPrintable(item.first + ": " + err));
            const QString out = p.recordingPath();
            QTest::qWait(1000);
            // Verify channel switch / stop cleanly finalizes the recording
            p.stop();
            QVERIFY(!p.isRecording());
            QVERIFY2(QFileInfo(out).size() > 10000, qPrintable(item.first + " produced empty MKV"));
            const QString probe = ffprobeSummary(out);
            QVERIFY2(probe.contains("matroska") && probe.contains("h264") && probe.contains("aac"), qPrintable(item.first + ": " + probe));
        }
    }
};
QTEST_MAIN(PlayerTests)
#include "player_tests.moc"
