#include "window.h"
#include <clocale>
int main(int argc,char** argv){
    QApplication app(argc,argv);
    // QApplication adopts the user's libc locale. libmpv requires a decimal dot.
    // Set only LC_NUMERIC, before background workers; keep the French Qt locale/UI.
    if(!std::setlocale(LC_NUMERIC,"C")){qCritical()<<"Impossible de configurer LC_NUMERIC pour MPV";return 2;}
    app.setApplicationName("AutoIPTV");app.setOrganizationName("AutoIPTV");QCommandLineParser parser;parser.addHelpOption();parser.addOption({"demo","Utiliser des données fictives, sans réseau"});parser.addOption({"test-video","Lire une vidéo locale dans une base temporaire sans réseau","path"});parser.addOption({"database","Chemin SQLite","path"});parser.addOption({"snapshot","Capture de la fenêtre (mode démo)","path"});parser.process(app);
    bool videoTest=parser.isSet("test-video");bool demo=parser.isSet("demo")||videoTest;QString testPath=videoTest?QFileInfo(parser.value("test-video")).absoluteFilePath():QString();if(videoTest&&!QFileInfo(testPath).isFile()){qCritical()<<"Fichier vidéo introuvable";return 2;}auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);QDir().mkpath(dir);QTemporaryDir temp;
    QString path=demo?temp.filePath("demo.db"):parser.isSet("database")?parser.value("database"):dir+"/autoiptv-pc.db";
    if(demo){Store store(path);QList<Channel> rows;auto t=QDateTime::currentSecsSinceEpoch()/1800*1800;QStringList names={"Info Québec","Télé Culture","Canal Découverte","Sports Direct","Cinéma Libre","Musique Plus","France Actualités","Télé Régions"};QString xml="<tv>";
        for(int i=0;i<names.size();++i){Channel c;c.id=QString::number(i);c.name=names[i];c.tvg=c.id;c.category=i%2?"Culture":"Actualités";c.url=videoTest?testPath:"https://example.invalid/"+c.id;c.favorite=i<2;rows<<c;xml+="<channel id='"+c.id+"'><display-name>"+c.name+"</display-name></channel>";for(int k=-1;k<5;++k){auto f=[](qint64 s){return QDateTime::fromSecsSinceEpoch(s,QTimeZone::UTC).toString("yyyyMMddHHmmss")+" +0000";};xml+="<programme channel='"+c.id+"' start='"+f(t+k*1800)+"' stop='"+f(t+(k+1)*1800)+"'><title>"+QStringList{"Le journal","Documentaire","Magazine","En direct","Reportages","Culture"}[ (i+k+7)%6 ]+"</title></programme>";}}
        xml+="</tv>";store.replacePlaylist(rows,{"DEMO"});QByteArray data=xml.toUtf8();QBuffer buf(&data);buf.open(QIODevice::ReadOnly);store.ingestEpg(buf,"DEMO",{"DEMO"},t);}
    Window w(path,demo);w.show();if(videoTest)QTimer::singleShot(100,&w,[&]{w.startTestPlayback();});if(parser.isSet("snapshot")){QTimer::singleShot(400,&w,[&]{bool ok=w.grab().save(parser.value("snapshot"));app.exit(ok?0:1);});}return app.exec();
}
