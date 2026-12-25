<div align="center">

# 📺 AutoIPTV

### Le guide TV IPTV qui va droit au but.

**Android / Google TV / Shield** · **PC Linux / Windows / macOS (Qt 6 / MPV)** · **Aucun compte** · **Aucune télémétrie**

[![Android](https://img.shields.io/badge/Android-1.0.7-3DDC84?logo=android&logoColor=white)](#-android--google-tv)
[![PC](https://img.shields.io/badge/PC-1.2.4-00E5FF?logo=qt&logoColor=white)](#-pc-linux)
[![License](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](LICENSE)
[![Kotlin](https://img.shields.io/badge/Kotlin-Compose%20TV-7F52FF?logo=kotlin&logoColor=white)](#stack)
[![Qt](https://img.shields.io/badge/Qt-6%20%2B%20libmpv-41CD52?logo=qt&logoColor=white)](#stack)

<br/>

*Un guide horaire moderne, des sources publiques, un lecteur instantané — sans abonnement, sans tracking, sans prise de tête.*

<br/>

<img src="docs/screenshot-guide.png" alt="AutoIPTV — Guide TV" width="100%" />

</div>

---

## ✨ Ce que ça fait

| | Fonctionnalité |
|---|---|
| 📡 | **Sources IPTV publiques** préconfigurées (FR / EN / CA / US, `iptv-org`) — modifiables à l’infini |
| 🗓️ | **Guide horaire EPG** (XMLTV) avec grille, programme en cours, progression en direct |
| ⚡ | **Aperçu vidéo en direct** dans le guide (coin supérieur gauche) + son réglable |
| 🔎 | **Recherche intelligente** (chaîne, catégorie, pays, émission) — insensible aux accents |
| ❤️ | **Favoris** + catégories + filtres langue/pays |
| 🩺 | **Auto-vérification des flux** : les chaînes mortes sont masquées, retestées automatiquement et rétablies dès qu’elles reviennent |
| 🕒 | **Fuseau horaire du guide** : automatique ou manuel (dont `America/Toronto` DST auto / GMT-5 fixe) — l’horaire s’affiche *à ton heure* |
| 🌍 | **Langue** : automatique (système) / Français / English — anglais par défaut en cas de doute |
| 💾 | **Sauvegarde / import** (texte) : favoris, réglages, URLs, santé des flux — compatible PC ↔ Android |
| 🔄 | **Mises à jour APK** depuis GitHub Releases (vérification + installation) |
| 🔒 | **Vie privée** : aucun compte, aucune télémétrie, aucun serveur perso |

---

## 📱 Android / Google TV

- UI **Compose for TV** pensée télécommande (D-pad, focus visible, zapping fluide).
- Lecteur **Media3 / ExoPlayer** (HLS), changement de piste audio/sous-titres.
- Aperçu guide en **player réutilisé** (pas de fuite mémoire) avec gestion du focus audio.
- Synchro M3U/EPG en arrière-plan (**WorkManager**), EPG parallèle, santé des flux avec backoff.

### Build

```bash
./gradlew :app:assembleDebug
# APK : app/build/outputs/apk/debug/app-debug.apk
```

> Android SDK + JDK 17 requis. Le script `tools/release.sh` gère le bump de version, les tests, le build et les SHA-256.

---

## 🖥️ PC (Linux / Windows / macOS)

- App native **Qt 6 / C++20** + **libmpv** (accélération matérielle).
- Même logique cœur : parsing M3U, fusion/dédoublonnage, EPG XMLTV, matching, santé des flux, sauvegarde.
- Probe/réseau en client HTTP socket (robuste, contournement d’un crash Qt 6.12.1 sur certains flux HTTPS).
- Volume aperçu guide à 50 % par défaut, muet/volume réglables.

### Build (Linux)

```bash
cmake -S pc -B pc/build -DCMAKE_BUILD_TYPE=Release
cmake --build pc/build -j$(nproc)
./pc/build/autoiptv
```

Dépendances (Arch/CachyOS) : `qt6-base qt6-multimedia-ffmpeg mpv`.

### Build (Windows / macOS)

```bash
cmake -S pc -B pc/build -DCMAKE_BUILD_TYPE=Release
cmake --build pc/build --config Release
```

Prérequis : **Qt 6** (Core/Gui/Widgets/Network/Sql) + **libmpv** (ou `mpv-2.dll` sur Windows) + CMake + compilateur C++20.  
Le code Qt/C++ est portable ; fournissez les libs Qt/mpv pour la plateforme cible.

---

## 🧠 Comment la santé des flux fonctionne

- Un flux est **éliminé** seulement sur une preuve nette (HTTP 4xx, page HTML, flux vide, HLS vide/malformé, segment HLS mort).
- Les erreurs réseau ambiguës (timeout, reset, 5xx) demandent une **confirmation** et **2 échecs** avant élimination.
- Les chaînes éliminées sont **retestées automatiquement** (backoff 24 h → 7 jours) puis **rétablies** dès qu’elles répondent.
- Une panne réseau globale **n’élimine rien**.

---

## 🧪 Tests

```bash
# PC
ctest --test-dir pc/build --output-on-failure
tools/test-pc-offline.sh

# Core offline (sans réseau)
tools/test-core-offline.sh

# Android
./gradlew testDebugUnitTest
```

---

## 🗂️ Structure

```text
app/                 # Android (Kotlin, Compose TV, Media3, Room, WorkManager)
pc/                  # PC Linux (Qt 6, libmpv, SQLite)
tools/               # build/release/tests/scripts
version.properties   # source de vérité des versions (Android + PC)
```

---

## 🔐 Confidentialité

- Aucun compte, aucune télémétrie, aucun tracking.
- Les listes M3U/EPG sont des URLs publiques configurables.
- La lecture est directe depuis les flux fournis.

---

## 📄 Licence

[GPL-3.0](LICENSE) — le code reste libre, y compris ses dérivés distribués.
