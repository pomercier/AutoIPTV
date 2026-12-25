# AutoIPTV PC — 1.2.4 (GPL-3.0-only)

Version Linux x86-64 native conçue pour CachyOS/KDE et RTX 3080, réalisée en parallèle de la branche Android TV (sans modifier les sources Android). Interface reproduite à partir des sources Compose : palette, menu latéral, guide EPG horaire à 90 minutes, favoris, recherche, paramètres et OSD. Le PC utilise Qt 6 et libmpv intégré avec rendu OpenGL ; `hwdec=auto-safe` privilégie un décodeur matériel compatible et bascule sur le logiciel si nécessaire.

## Lancer
```bash
cd /home/pomercier/Disque_dur/Projet_tv
./pc/launch.sh
```
L'exécutable compilé se trouve dans `pc/build/autoiptv`. Dans l'archive portable, `./launch.sh` utilise l'exécutable inclus. Aucune installation système ni compte requis si les dépendances sont déjà présentes.

Pour reconstruire sur CachyOS :
```bash
# Seulement si des dépendances sont absentes :
sudo pacman -S --needed qt6-base mpv zlib cmake ninja gcc pkgconf
cmake -S pc -B pc/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build pc/build -j4
ctest --test-dir pc/build --output-on-failure

# Ou, depuis la racine, version Android + PC, tests et SHA-256 :
./tools/release.sh
./tools/release.sh --no-bump
```
La version PC provient de `version.properties` à la racine (source unique partagée avec Android) et est injectée dans CMake et l'écran Paramètres Qt.

Mode démo hors réseau, isolé dans une base et un fichier de préférences temporaires :
```bash
./pc/launch.sh --demo
```

## Commandes
- Souris : double-clic sur une chaîne, clic sur les catégories et onglets, clic droit pour favoris.
- Flèches / Entrée : navigation clavier ou télécommande mappée au clavier. Entrée prolongée (650 ms) ou F : favoris.
- Un aperçu vidéo de la chaîne sélectionnée s'affiche en haut à gauche du guide avec le titre, l'horaire et la progression du programme; son volume est réglable dans Paramètres (coupé ou ±10 %, 50 % par défaut). Ce réglage ne change pas le volume système de la lecture plein écran. L'aperçu est libéré en quittant le guide ou en lançant la lecture plein écran et ne modifie jamais le score de santé.
- Recherche insensible aux accents, à la casse et aux espaces multiples, y compris dans les titres et descriptions des émissions.
- Sauvegarde/restauration dans Paramètres au format texte UTF-8 compatible avec Android (sources, préférences, favoris et santé des flux).
- En lecture plein écran : ↑/↓ zapping dans la sélection, Entrée/←/Espace OSD (5 s), →/I/Menu pistes audio/sous-titres, F favori, Échap retour au guide. F11 bascule le plein écran dans le guide.
- Les favoris et la santé des chaînes sont stockés dans SQLite. Le PC a sa propre base ; le partage avec la Shield passe par l'export/import de sauvegarde.
- Synchronisation automatique au lancement puis selon échéance (M3U : 12 h, EPG : 24 h, vérification des flux : 6 h et après chaque M3U). Le sondage suit les variantes/segments HLS (3 niveaux) comme sur Android. Une réponse invalide définitive (HTTP 4xx, HTML, flux vide, HLS vide/malformé ou segment mort) élimine immédiatement la chaîne; les erreurs réseau ambiguës sont confirmées et exigent deux échecs consécutifs, et un réseau globalement indisponible n'efface rien. Les chaînes éliminées restent en base et sont revérifiées automatiquement avec un délai progressif (24 h, 48 h, … 7 jours); un succès les rétablit. L'application doit être ouverte pour le scheduler PC. Les données restent disponibles hors connexion ; les tentatives échouées sont espacées.
- L'EPG est traité en flux avec zlib et QXmlStreamReader, sans XML complet en mémoire. Publication transactionnelle par fournisseur depuis des tables temporaires. L'ancien guide est conservé en cas d'échec.
- La mise à jour automatique concerne les données M3U/EPG. Pas d'auto-installation de l'exécutable PC : la version Android a un mécanisme distinct, incompatible avec Linux.

## Vérifications
Les suites QtTest de parsing, correspondance, santé, transactions, recherche, sauvegarde et intégration UI hors écran passent. Les tests d'intégration de sondage utilisent un serveur HTTP local (TS, HLS, 404, délais dépassés, panne globale, élimination/rétablissement en base). La lecture d'un flux réel et l'accélération NVIDIA doivent encore être validées en session graphique normale : le sandbox ne permet ni DNS externe ni ouverture d'un serveur X privé. L'aperçu du guide utilise des données fictives.

## Correctif lecteur 1.0.1
Le mode OpenGL reste prioritaire. En cas de contexte indisponible, d'erreur de sortie vidéo ou de première image absente malgré le chargement, le lecteur bascule vers une surface mémoire libmpv, indépendante d'OpenGL, avec `hwdec=auto-copy` si un décodeur matériel compatible est disponible. Le rendu de secours est limité à 1280×720 ; l'image s'adapte à la fenêtre. Ce mode est destiné à la compatibilité, pas à la qualité maximale.
Les erreurs de démarrage du lecteur ou du rendu ne sont pas assimilées à une chaîne morte. En cours de lecture, R relance la chaîne, y compris après erreur.

Forcer le mode compatible si nécessaire (sans modifier la base) :
```bash
AUTOIPTV_RENDERER=software ./pc/launch.sh
```
Test local sans connexion Internet ni modification de la base IPTV :
```bash
./pc/launch.sh --test-video "$PWD/app/src/androidTest/assets/playback_fixture.mp4"
```
La mire vidéo H.264 avec tonalité AAC dure 10 secondes. En cas de souci graphique, précéder la commande de `AUTOIPTV_RENDERER=software`.

Les tests PC utilisent réellement libmpv pour décoder et afficher en mémoire une vidéo H.264/AAC, un flux HLS local et un MPEG-TS et un manifeste DASH local. Ils vérifient les pixels de l'image, la réussite après 5 secondes et l'absence d'erreurs parasites lors des zappings rapides. Sortie audio nulle en test isolé uniquement ; la sortie audio normale est conservée pour l'utilisateur.

## Correctif 1.0.2 — locale française
Le défaut `Lecteur MPV indisponible : mpv_create` a été reproduit sous `fr_CA.utf8`. Qt adopte la locale système, avec virgule décimale, alors que libmpv exige explicitement la catégorie C `LC_NUMERIC=C`. L'application normalise uniquement cette catégorie après QApplication et avant les threads de travail ; une seconde garde protège l'initialisation du lecteur. La configuration régionale du système et les libellés français ne changent pas. Aucun nouveau moteur n'est nécessaire pour ce défaut précis.
