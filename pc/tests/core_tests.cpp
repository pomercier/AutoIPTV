#include "../src/core.h"
#include <QtTest>
#include <zlib.h>
class CoreTests:public QObject{
    Q_OBJECT
    QList<Channel> list(QString urls="a") {QByteArray data="#EXTM3U\n";for(auto s:urls.split(','))data+=QString("#EXTINF:-1 tvg-id=\"qc\" group-title=\"Info, Québec\",Télé Québec HD\n#EXTVLCOPT:http-user-agent=TV Client\n%1\n").arg(s).toUtf8();QBuffer b(&data);b.open(QIODevice::ReadOnly);return parseM3u(b,QUrl("https://example.org/list.m3u"));}
private slots:
    void parser(){auto c=list().first();QCOMPARE(c.name,"Télé Québec HD");QCOMPARE(c.category,"Info, Québec");QCOMPARE(c.agent,"TV Client");QCOMPARE(c.url,"https://example.org/a");QCOMPARE(list("a,a").size(),1);QCOMPARE(normalize("Télé Québec HD QC"),"tele quebec");}
    void merge(){auto old=list("a,b");old[0].failures=5;old[0].favorite=true;auto fresh=mergePlaylist(list("b,a"),old);QCOMPARE(fresh[1].id,old[0].id);QCOMPARE(fresh[1].failures,5);auto changed=mergePlaylist(list("c"),{old[0]});QCOMPARE(changed[0].failures,0);QVERIFY(changed[0].favorite);}
    void matching(){auto c=list().first();QList<Alias> a{{"CA","other","tele quebec"},{"FR","qc","other"}};QCOMPARE(matchEpg(c,a,{"CA","FR"})->id,"qc");c.tvg.clear();QCOMPARE(matchEpg(c,a,{"CA","FR"})->id,"other");a<<Alias{"FR","x","tele quebec"};QCOMPARE(matchEpg(c,a,{"CA","FR"})->id,"other");}
    void matchingHdVariants(){Channel c;c.name="CBC News Network (1080p)";c.tvg="CBCNewsNetwork.ca@SD";QList<Alias> a{{"CA","CBC.News.Network.ca2","cbc news network"},{"CA","CBC.News.Network.HD.ca2","cbc news network"}};auto m=matchEpg(c,a,{"CA"});QVERIFY(m);QCOMPARE(m->id,"CBC.News.Network.HD.ca2");}
    void dedupUrls(){auto r=deduplicateUrls({"https://IPTV-ORG.github.io:443/iptv/countries/ca.m3u","https://iptv-org.github.io/iptv/countries/ca.m3u","  https://iptv-org.github.io/iptv/countries/us.m3u "});QCOMPARE(r.size(),2);QCOMPARE(defaultM3uUrls().size(),314);QCOMPARE(deduplicateUrls(defaultM3uUrls()).size(),314);QVERIFY(defaultEpgUrls().size()>=10);}
    void dedupChannels(){Channel a;a.id="1";a.name="CBC News (480p) [Geo-blocked]";a.tvg="CBCNews.ca";a.category="Autres";a.url="http://e.org/sd.m3u8";Channel b;b.id="2";b.name="CBC News (1080p)";b.tvg="cbcnews.ca";b.logo="https://l.png";b.category="News";b.url="https://e.org/hd.m3u8";Channel c;c.id="3";c.name="CBC News HD CA";c.category="News";c.url="https://e.org/other.m3u8";auto r=deduplicateChannels({a,b,c});QCOMPARE(r.size(),1);QCOMPARE(r[0].url,"https://e.org/hd.m3u8");QCOMPARE(r[0].logo,"https://l.png");}
    void countryLanguage(){QByteArray d="#EXTM3U\n#EXTINF:-1 tvg-id=\"ICI.ca@HD\" group-title=\"News\",ICI Télé\nhttps://e.org/1.m3u8\n";QBuffer b(&d);b.open(QIODevice::ReadOnly);auto c=parseM3u(b,QUrl("https://iptv-org.github.io/iptv/subdivisions/ca-qc.m3u")).first();QCOMPARE(c.country,"Canada");QCOMPARE(c.language,"Français");QByteArray e="#EXTM3U\n#EXTINF:-1 tvg-id=\"CNN.us@SD\" group-title=\"News\",CNN\nhttps://e.org/2.m3u8\n";QBuffer b2(&e);b2.open(QIODevice::ReadOnly);auto u=parseM3u(b2,QUrl("https://iptv-org.github.io/iptv/countries/us.m3u")).first();QCOMPARE(u.country,"États-Unis");QCOMPARE(u.language,"Anglais");}
    void streamClassifier(){QCOMPARE(classifyStreamResponse(404,{},{}),StreamVerdict::Dead);QCOMPARE(classifyStreamResponse(503,{},{}),StreamVerdict::Unreachable);
        QCOMPARE(classifyStreamResponse(200,QByteArray("#EXTM3U\n#EXTINF:-1,x\nhttp://e.org/x.m3u8\n"),"application/vnd.apple.mpegurl"),StreamVerdict::Ok);
        QCOMPARE(classifyStreamResponse(200,QByteArray("#EXTM3U\n"),"application/vnd.apple.mpegurl"),StreamVerdict::Dead);
        QCOMPARE(classifyStreamResponse(200,QByteArray("<!DOCTYPE html><html><body>Erreur</body></html>"),"text/html"),StreamVerdict::Dead);
        QByteArray ts(376,'\x47');QCOMPARE(classifyStreamResponse(200,ts,"video/mp2t"),StreamVerdict::Ok);
        QCOMPARE(classifyStreamResponse(200,QByteArray("{\"error\":\"expired\"}"),"application/json"),StreamVerdict::Dead);
    }
    void healthElimination(){QTemporaryDir tmp;Store s(tmp.filePath("db"));auto c=list().first();s.replacePlaylist({c},{});QCOMPARE(s.channels().size(),1);
        s.markDead(c);QCOMPARE(s.channels().size(),0);QCOMPARE(s.hiddenCount(),1);QCOMPARE(s.channels(true).first().failures,2);
        s.resetHealth();QCOMPARE(s.channels().size(),1);QCOMPARE(s.hiddenCount(),0);QCOMPARE(s.channels().first().failures,0);
        s.fail(c);QCOMPARE(s.channels().size(),1);s.fail(c);QCOMPARE(s.channels().size(),0);QCOMPARE(s.hiddenCount(),1);
        s.resetHealth();QCOMPARE(s.channels().size(),1);
    }
    void searchHelpers(){
        QCOMPARE(searchFold("  Télé Québec  "), QString("tele quebec"));
        QVERIFY(searchFold("Émission spéciale d'été").contains(searchFold("emission speciale")));
        QCOMPARE(hlsFirstUri("#EXTM3U\n#EXTINF:4,\nseg.ts\n",QUrl("https://e.org/live/index.m3u8")), QString("https://e.org/live/seg.ts"));
        QVERIFY(hlsFirstUri("#EXTM3U\n",QUrl("https://e.org/live/index.m3u8")).isEmpty());
        QVERIFY(isHlsResponse(QByteArray("#EXTM3U\n#EXTINF:4,\nseg.ts\n"),"application/vnd.apple.mpegurl"));
        QVERIFY(!isHlsResponse(QByteArray("#EXTM3U\n"),"application/vnd.apple.mpegurl"));
    }
    void backupRoundTrip(){
        Config cfg;cfg.m3uUrls={"https://example.org/list.m3u","https://example.org/list.m3u"};cfg.epgUrls={"https://example.org/guide.xml"};cfg.hide=false;cfg.previewMuted=true;cfg.previewVolume=35;
        Channel fav;fav.id="id-1";fav.url="https://example.org/live.m3u8";fav.favorite=true;fav.failures=3;fav.failedAt=1700000000;
        Channel ignored;ignored.id="id-2";ignored.url="https://example.org/other.m3u8";
        auto d=decodeBackup(encodeBackup(cfg,{fav,ignored}));
        QCOMPARE(d.config.m3uUrls,QStringList{"https://example.org/list.m3u"});
        QCOMPARE(d.config.epgUrls,QStringList{"https://example.org/guide.xml"});
        QCOMPARE(d.config.hide,false);QCOMPARE(d.config.previewMuted,true);QCOMPARE(d.config.previewVolume,35);
        QCOMPARE(d.channels.size(),1);QCOMPARE(d.channels[0].id,"id-1");QCOMPARE(d.channels[0].url,fav.url);
        QVERIFY(d.channels[0].favorite);QCOMPARE(d.channels[0].failures,3);QCOMPARE(d.channels[0].failedAt,1700000000LL);
        QVERIFY_EXCEPTION_THROWN(decodeBackup("not a backup"),std::runtime_error);
        QCOMPARE(healthRetryDelaySec(2),HEALTH_RETRY_BASE_SEC);QCOMPARE(healthRetryDelaySec(3),2*HEALTH_RETRY_BASE_SEC);QCOMPARE(healthRetryDelaySec(20),HEALTH_RETRY_MAX_SEC);
        Channel dead;dead.active=false;dead.failures=2;dead.failedAt=1000;QVERIFY(healthRetryDue(dead,1000+HEALTH_RETRY_BASE_SEC));QVERIFY(!healthRetryDue(dead,1000+HEALTH_RETRY_BASE_SEC-1));
        dead.active=true;QVERIFY(!healthRetryDue(dead,1000+HEALTH_RETRY_BASE_SEC*3));
    }
    void localHttpProbeIntegration(){
        qputenv("AUTOIPTV_PROBE_TIMEOUT_MS","100");
        QTcpServer server;QVERIFY(server.listen(QHostAddress::LocalHost,0));
        QByteArray ts(376,'\x47');
        QObject::connect(&server,&QTcpServer::newConnection,&server,[&](){
            while(auto* s=server.nextPendingConnection()){
                auto buffer=std::make_shared<QByteArray>();
                QObject::connect(s,&QTcpSocket::readyRead,s,[s,buffer,&ts](){
                    buffer->append(s->readAll());
                    if(!buffer->contains("\r\n\r\n"))return;
                    QByteArray path=buffer->split('\n').first().split(' ').value(1);
                    QByteArray body,status="200 OK",type="application/octet-stream";
                    if(path=="/ts"){body=ts;type="video/mp2t";}
                    else if(path=="/hls.m3u8"){body="#EXTM3U\n#EXTINF:4,\n/hls/seg.ts\n";type="application/vnd.apple.mpegurl";}
                    else if(path=="/hls/seg.ts"){body=ts;type="video/mp2t";}
                    else if(path=="/404"){status="404 Not Found";type="text/plain";}
                    else if(path=="/slowhls"){s->write("HTTP/1.1 200 OK\r\nContent-Type: application/vnd.apple.mpegurl\r\nContent-Length: 100\r\nConnection: close\r\n\r\n#EXTM3U\n");s->flush();return;}
                    else if(path=="/slow"){return;}
                    else {status="404 Not Found";type="text/plain";}
                    QByteArray response="HTTP/1.1 "+status+"\r\nContent-Type: "+type+"\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body;
                    s->write(response);s->flush();s->disconnectFromHost();
                });
                QObject::connect(s,&QTcpSocket::disconnected,s,&QObject::deleteLater);
            }
        });
        QTemporaryDir tmp;QString db=tmp.filePath("db");QString base=QString("http://127.0.0.1:%1").arg(server.serverPort());
        auto make=[&](QString id,QString path,int failures=0){Channel c;c.id=id;c.name=id;c.url=base+path;c.failures=failures;return c;};
        Channel revived=make("revive","/ts",2);revived.active=false;
        {Store s(db);s.replacePlaylist({make("ts","/ts"),make("hls","/hls.m3u8"),make("dead","/404"),make("slow","/slow"),make("slowhls","/slowhls"),revived},{});revived.failedAt=QDateTime::currentSecsSinceEpoch()-30*3600;s.applyBackupState({revived});}
        QStringList notes;
        auto runHealth=[&](){Synchronizer sync(db);QObject::connect(&sync,&Synchronizer::finished,[&](QString m){notes<<m;});sync.synchronize(Config{},false,false,true);};
        runHealth();
        {Store s(db);QCOMPARE(s.hiddenCount(),1);QVERIFY(s.channels().size()==5);auto rows=s.channels(true);auto find=[&](QString id){for(auto& c:rows)if(c.id==id)return c;return Channel{};};
            QVERIFY(find("ts").active);QVERIFY(find("hls").active);QVERIFY(find("revive").active);QCOMPARE(find("revive").failures,0);
            QVERIFY(!find("dead").active);QCOMPARE(find("dead").failures,2);
            QVERIFY(find("slow").active);QCOMPARE(find("slow").failures,1);
            QVERIFY(find("slowhls").active);QCOMPARE(find("slowhls").failures,1);}
        QVERIFY(notes.last().contains("éliminée"));
        runHealth();
        {Store s(db);QCOMPARE(s.hiddenCount(),3);auto rows=s.channels(true);for(auto& c:rows)if(c.id=="slow"||c.id=="slowhls"){QVERIFY(!c.active);QCOMPARE(c.failures,2);}}
        // Global outage: all probes unreachable -> abort without touching channels.
        QTemporaryDir tmp2;QString db2=tmp2.filePath("db");
        {Store s(db2);s.replacePlaylist({make("a","/slow"),make("b","/slow")},{});}
        {Synchronizer sync(db2);sync.synchronize(Config{},false,false,true);}
        {Store s(db2);QCOMPARE(s.hiddenCount(),0);QCOMPARE(s.channels().size(),2);for(auto& c:s.channels())QCOMPARE(c.failures,0);bool aborted=false;for(auto& st:s.statuses())if(st.type=="HEALTH")aborted=st.error.contains("Réseau indisponible");QVERIFY(aborted);}
        qunsetenv("AUTOIPTV_PROBE_TIMEOUT_MS");
    }
    void epg(){QTemporaryDir tmp;Store s(tmp.filePath("db"));s.replacePlaylist(list(),{"CA"});qint64 t=xmlTime("20261220120000 -0500");QCOMPARE(t,QDateTime(QDate(2026,12,20),QTime(17,0),QTimeZone(0)).toSecsSinceEpoch());QCOMPARE(xmlTime("20260230120000 +0000"),0);
        QByteArray xml="<tv><channel id='qc'><display-name>Télé Québec</display-name></channel><programme channel='qc' start='20261220120000 -0500' stop='20261220130000 -0500'><title lang='en'>News</title><title lang='fr'>Nouvelles</title></programme></tv>";auto gzpath=tmp.filePath("guide.xml.gz");auto g=gzopen(QFile::encodeName(gzpath).constData(),"wb");QVERIFY(g);QCOMPARE(gzwrite(g,xml.constData(),unsigned(xml.size())),xml.size());QCOMPARE(gzclose(g),Z_OK);s.ingestEpgFile(gzpath,"CA",{"CA"},t);auto c=s.channels().first();QCOMPARE(c.epg,"qc");QCOMPARE(s.programs(c,t,t+7200).first().title,"Nouvelles");
        s.fail(c);s.fail(c);QCOMPARE(s.channels(true).first().failures,2);QCOMPARE(s.channels().size(),0);s.healthy(c);QCOMPARE(s.channels().first().failures,0);
        QByteArray bad="<tv/>";QBuffer bb(&bad);bb.open(QIODevice::ReadOnly);QVERIFY_EXCEPTION_THROWN(s.ingestEpg(bb,"CA",{"CA"},t),std::runtime_error);QCOMPARE(s.programs(c,t,t+7200).size(),1);}
    void recordingPathsAndStorage(){
        QCOMPARE(sanitizeFileComponent("ICI / Radio:Canada*TV?"), QString("ICI_Radio_Canada_TV"));
        QCOMPARE(sanitizeFileComponent("  CON  "), QString("enregistrement"));
        QCOMPARE(sanitizeFileComponent("nul..."), QString("enregistrement"));
        QCOMPARE(sanitizeFileComponent("Canal...  "), QString("Canal"));
        QCOMPARE(formatDurationHms(338), QString("05:38"));
        QCOMPARE(formatDurationHms(3661), QString("01:01:01"));
        QVERIFY(formatByteSize(512).endsWith("o"));
        QVERIFY(formatByteSize(42LL * 1024 * 1024).contains("Mo"));
        QVERIFY(formatByteSize(2LL * 1024 * 1024 * 1024).contains("Go"));

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QString dest = tmp.filePath("nested/external_drive_sim");
        QString err; qint64 avail = -1;
        QVERIFY2(prepareWritableDirectory(dest, &err, &avail), qPrintable(err));
        QVERIFY(QDir(dest).exists());

        const QDateTime dt(QDate(2026, 12, 28), QTime(2, 15, 3));
        const QString p1 = buildRecordingFilePath(dest, "TVA: Québec", "Le Téléjournal / 18h", dt);
        QVERIFY(p1.endsWith(".mkv"));
        QVERIFY(p1.contains("TVA_Québec_Le_Téléjournal_18h_2026-12-28_02-15-03.mkv"));
        // Create file so collision avoidance kicks in
        QFile f(p1); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        const QString p2 = buildRecordingFilePath(dest, "TVA: Québec", "Le Téléjournal / 18h", dt);
        QVERIFY(p2.endsWith("_2.mkv"));
        QVERIFY(p1 != p2);

        // Mounted volumes detection should return at least one writable volume on desktop OS
        const auto vols = availableStorageVolumes();
        QVERIFY(!vols.isEmpty());
        for (const auto& v : vols) {
            QVERIFY(!v.rootPath.isEmpty());
            QVERIFY(v.bytesTotal > 0);
        }

        // HLS master playlist highest-variant resolution
        const QByteArray multiVariant =
            "#EXTM3U\n"
            "#EXT-X-VERSION:3\n"
            "#EXT-X-MEDIA:TYPE=CLOSED-CAPTIONS,GROUP-ID=\"cc\",NAME=\"CC1\",INSTREAM-ID=\"CC1\"\n"
            "#EXT-X-STREAM-INF:BANDWIDTH=728000,RESOLUTION=640x360,CLOSED-CAPTIONS=\"cc\"\n"
            "low/chunklist.m3u8\n"
            "#EXT-X-STREAM-INF:BANDWIDTH=3192000,RESOLUTION=1920x1080,CLOSED-CAPTIONS=\"cc\"\n"
            "high/chunklist.m3u8?token=abc\n"
            "#EXT-X-STREAM-INF:BANDWIDTH=1500000,RESOLUTION=1280x720\n"
            "mid/chunklist.m3u8\n";
        bool isMaster = false, hasSepAudio = false;
        const QString best = resolveHighestHlsVariant(multiVariant, QUrl("https://cdn.example.org/live/master.m3u8"), &isMaster, &hasSepAudio);
        QVERIFY(isMaster);
        QVERIFY(!hasSepAudio);
        QCOMPARE(best, QString("https://cdn.example.org/live/high/chunklist.m3u8?token=abc"));

        // Separate external audio rendition must NOT collapse to video-only variant
        const QByteArray sepAudioMaster =
            "#EXTM3U\n"
            "#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"aud\",NAME=\"FR\",URI=\"audio_fr.m3u8\"\n"
            "#EXT-X-STREAM-INF:BANDWIDTH=3000000,AUDIO=\"aud\"\n"
            "video_1080p.m3u8\n";
        const QString keptEmpty = resolveHighestHlsVariant(sepAudioMaster, QUrl("https://cdn.example.org/live/master.m3u8"), &isMaster, &hasSepAudio);
        QVERIFY(isMaster);
        QVERIFY(hasSepAudio);
        QVERIFY(keptEmpty.isEmpty());
    }
};
QTEST_GUILESS_MAIN(CoreTests)
#include "core_tests.moc"
