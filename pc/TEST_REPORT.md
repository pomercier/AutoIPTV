# Validation PC — 20 décembre 2026

- CMake/Ninja release x86-64, Qt 6.12.1, libmpv 2.6.0 : compilation réussie.
- Tests QtTest : 2 suites réussies (core_tests et ui_tests).
- M3U : métadonnées, URL relative, User-Agent, suppression des doublons.
- Fusion : préservation des favoris et des scores lors du réordonnancement, remise à zéro à changement d'URL.
- EPG : id exact prioritaire, fallback normalisé non ambigu, fuseau horaire, XMLTV gzip en flux, français privilégié, conservation du guide après échec.
- SQLite : comptage et réinitialisation des échecs, persistance du guide.
- UI : navigation favoris/catégories/recherche/paramètres, filtre des chaînes masquées, navigation Entrée et F ; capture réelle de la fenêtre Qt hors écran en mode démonstration.
- Réseau réel : DNS indisponible dans le sandbox.
- OpenGL/flux réels : serveur X privé refusé par le sandbox ; pas de validation de la vidéo intégrée ni du décodage matériel sur matériel réel.
- Android : aucune source modifiée.

## Révision 1.0.1 : correctif lecture
- 3 suites Qt exécutées : core_tests, ui_tests, player_tests.
- player_tests utilise de vraies vidéos H.264/AAC générées par FFmpeg (MP4, HLS local, MPEG-TS, DASH local). Vérification des images rendues (pixels non noirs), audio présent dans les pistes, lecture continue 5 s, échec fichier inexistant et récupération après zapping rapide.
- Décodage/rendu de secours libmpv vérifiés via le plugin Qt offscreen, sortie audio nulle de test.
- GPU/OpenGL matériel et flux IPTV réseau non validables dans le sandbox. Le mode OpenGL natif est privilégié et le mode compatible restaure l'affichage si le contexte échoue.
- Base locale existante consultée en lecture seule : 517 chaînes actives et une seule erreur de flux enregistrée au moment du diagnostic. Aucune modification des favoris/paramètres de cette base.

## Version 1.0.2 — défaut mpv_create
- Avant correction : l'ancien exécutable de test lancé sous LC_ALL=fr_CA.utf8 reproduit exactement « Non-C locale detected » puis « Lecteur MPV indisponible : mpv_create » ; aucune image.
- Après correction : le démarrage normalise LC_NUMERIC uniquement. Test ciblé qui impose réellement la virgule décimale fr_CA, ouvre un fichier H.264/AAC, vérifie au moins cinq images rendues et l'absence d'échec de santé. Suite complète exécutée également sous LC_ALL=fr_CA.utf8.
- Aucune modification Android : la locale C de libmpv ne concerne pas Media3.


## Révision 24 décembre 2026 — aperçu, santé, sauvegarde et versionnement (PC 1.2.0)
- Version PC lue depuis `version.properties` à la racine et injectée via `version.h` généré; le libellé Paramètres affiche la version centralisée. `tools/release.sh` construit et teste Android + PC puis imprime les SHA-256.
- 4/4 suites QtTest réussies (core_tests, ui_tests, player_tests, player_tests_fr_CA). `core_tests` vérifie le classifieur, le suivi HLS variante→segment, HTTP 404, les timeouts et transferts partiels ambigus, l'élimination en base, le backoff de revérification (24 h → 7 jours), le rétablissement automatique et l'abandon sans modification lors d'une panne réseau globale.
- `core_tests` vérifie aussi la recherche sans accents/casse (chaînes et titres/descriptions d'émissions), le format de sauvegarde partagé (UTF-8/Base64URL, timestamps ms ↔ s) et le roundtrip.
- `ui_tests` vérifie la recherche accentuée sur les émissions et les contrôles du son d'aperçu (coupé/volume par pas de 10 %, 50 % par défaut).
- L'aperçu du guide reste dans le coin supérieur gauche, avec titre/horaire/progression; son volume/mute est réglable dans Paramètres sans toucher au volume plein écran, il est libéré en quittant le guide ou en lançant la lecture et n'est pas relié aux signaux de santé.
- Sauvegarde/restauration PC disponible dans Paramètres (fichier texte compatible Android : sources, préférences, favoris et santé), sans partage automatique de base.
- Flux IPTV réels et lecture de l'aperçu non validés en réseau dans le sandbox.
