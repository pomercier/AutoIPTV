# Rapport de validation — 20 décembre 2026

## Résultats
- Tests JVM des sources réelles M3U, XMLTV, fusion et association EPG : 12/12 réussis.
- Manifestes et ressources XML : parsing syntaxique réussi.
- Wrapper Gradle 8.11.1 : extrait du paquet Gradle local, intégrité ZIP vérifiée.
- Tentative Gradle : échoue avant la compilation, ouverture du socket du daemon interdite (java.net.SocketException: Operation not permitted).
- Dépendances non présentes dans le cache local (Kotlin Gradle plugin, Compose TV, Room, Media3, WorkManager, OkHttp). DNS externe indisponible.
- ADB : socket serveur interdit. Aucun test Shield ou émulateur.
- APK : non produit. Aucun résultat de compilation, lint ou test d'intégration Android ne peut être revendiqué.

## Recette à faire après compilation autorisée
1. Installer l'APK arm64-compatible sur Shield Pro et vérifier lancement depuis Leanback.
2. Vérifier première synchronisation, URLs Canada/France, horaires et correspondance réelle.
3. Tester D-pad sur toutes les vues, champs clavier TV, focus retour, OK prolongé.
4. Tester flux HLS, DASH, progressif, HTTP 403/404/503 et timeout 8 s.
5. Vérifier compteurs après deux échecs, 5 s de lecture, changement URL et réinitialisation.
6. Vérifier reprise après arrêt/redémarrage, tâches périodiques différables, fonctionnement hors réseau.
7. Mesurer mémoire XMLTV et lecture, stabilité après 100 zappings; s'assurer que codecs matériels sont employés quand supportés.
8. Tester installation APK uniquement avec deux versions signées de la même clé, contrôle SHA-256 et validation utilisateur.

## Révision lecteur 1.0.1 — 20 décembre 2026
- JVM : 14/14 tests de production hors Android, dont les deux tests de la machine d'état de lecture vidéo/radio.
- Media3 : test instrumenté ajouté (mire H.264/AAC locale, surface ImageReader, réception effective d'images, remise à zéro du score après 5 s, remplacement rapide d'une session et protection contre sa libération tardive).
- Compilation APK et lancement instrumenté non confirmés : tentative Gradle échouée avant compilation (socket interdit), dépendances Android toujours absentes du cache. Aucun APK prétendument validé.
- PC : voir pc/TEST_REPORT.md. Les correctifs Android et PC sont distincts.


## Révision 24 décembre 2026 — aperçu, santé, sauvegarde et versionnement (Android 1.0.3 / PC 1.2.0)
- Versionnement centralisé dans `version.properties` : Gradle (`versionCode`/`versionName`), CMake (`version.h` généré) et libellé Qt consomment la même source; `tools/release.sh` incrémente, synchronise les README, teste, construit APK + PC et affiche les SHA-256 (`--no-bump` pour reconstruire la version courante).
- Android : `./build-apk.sh` réussi — tests unitaires JVM 38/38 (`CoreTest` 24, `M3uParserTest` 7, `ProbeIntegrationTest` 7), lint 0 erreur / 19 avertissements, APK debug et APK de test instrumenté assemblés.
- Android : `ProbeIntegrationTest` démarre un serveur HTTP local (TS, HLS variante→segment, HLS mort, 404, timeout, HLS partiel interrompu, panne globale, backoff et rétablissement) et vérifie l'absence de modification en cas de panne réseau.
- Android : aperçu sur un seul ExoPlayer réutilisable avec gestion explicite du focus audio, son réglable/coupé (50 % par défaut), recherche sans accents ni casse sur chaînes et émissions, sauvegarde/restauration compatible PC.
- Android : revérification automatique des chaînes éliminées avec backoff 24 h → 48 h → … 7 jours et rétablissement automatique après succès; les erreurs de l'aperçu n'alimentent jamais la santé.
- PC : compilation CMake/Ninja Release réussie; `ctest` 4/4 suites (core_tests, ui_tests, player_tests, player_tests_fr_CA) réussies. `core_tests` couvre le serveur HTTP local (TS/HLS/404/timeout/HLS partiel/panne globale/élimination et rétablissement en base), la sauvegarde, la recherche et le backoff; `ui_tests` couvre la recherche accentuée/émissions et les réglages du son d'aperçu.
- PC : capture hors écran du guide en mode démo avec l'aperçu dans le coin supérieur gauche (titre, horaire et progression du programme superposés); le flux de démo est volontairement absent.
- Hors Gradle : `tools/test-core-offline.sh` 24/24 tests réussis (parseurs, fusion, EPG, classifieur, résolution HLS, recherche, sauvegarde et backoff).
- Vérification réseau réelle des chaînes, lecture du flux d'aperçu, focus audio Media3 et rendu matériel non validés dans le sandbox; à confirmer sur la Shield et sur le PC.
