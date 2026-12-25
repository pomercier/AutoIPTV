#pragma once
#include <QtCore>

inline QString appLang(QString lang) {
    if (lang == "fr" || lang == "en") return lang;
    const QString sys = QLocale::system().name().toLower();
    if (sys.startsWith("fr")) return "fr";
    return "en"; // default to English when uncertain
}

inline QString trUi(const QString& lang, const QString& key) {
    static const QHash<QString, QHash<QString, QString>> m = {
        {"fr", {
            {"settings","Paramètres"}, {"back_guide","← Guide"}, {"force_sync","Forcer la mise à jour maintenant"},
            {"syncing","Synchronisation en cours…"}, {"reset_hidden","Réinitialiser les chaînes masquées"},
            {"hide_offline","Masquer les chaînes hors ligne : "}, {"yes","OUI"}, {"no","NON"},
            {"m3u_sources","Playlists M3U (nombre illimité, doublons éliminés automatiquement)"},
            {"epg_sources","Sources EPG / Horaire des émissions"},
            {"preview","Aperçu vidéo du guide"},
            {"preview_muted","Son de l'aperçu : COUPÉ"}, {"preview_on","Son de l'aperçu : ACTIVÉ (%1 %)"},
            {"preview_minus","Aperçu −10 %"}, {"preview_plus","Aperçu +10 %"},
            {"preview_note","Ce réglage s'applique uniquement à l'aperçu; la lecture plein écran garde le volume système."},
            {"timezone","Fuseau horaire du guide"}, {"timezone_label","Fuseau horaire :"},
            {"timezone_note","Les heures du guide sont affichées dans ce fuseau (pas l'heure d'origine du pays de la chaîne)."},
            {"language","Langue de l'application"}, {"language_label","Langue :"},
            {"language_updated","Langue mise à jour."}, {"tz_updated","Fuseau horaire mis à jour."},
            {"guide","Guide"}, {"all","Toutes"}, {"favorites","★ Favoris"}, {"categories","CATÉGORIES"},
            {"search","Rechercher une chaîne ou une émission..."}, {"no_results","Aucun résultat. Essayez un autre filtre."},
            {"channels","Chaînes"}, {"export","Exporter la sauvegarde..."}, {"import","Importer une sauvegarde..."},
            {"backup","Sauvegarde"}, {"backup_note","Exporte ou importe vos favoris, paramètres, URLs et santé des flux dans un fichier texte."},
            {"now","Maintenant"}, {"watch","▶ Regarder"}, {"no_epg","Aucun programme disponible pour cette chaîne pour le moment."},
            {"status_active","Chaîne active"}, {"status_hidden","Hors ligne (masquée après 2 échecs)"}, {"status_retry","Hors ligne (nouvel essai automatique prévu)"},
            {"auto","Automatique (système)"}, {"english","English"}, {"french","Français"},
        }},
        {"en", {
            {"settings","Settings"}, {"back_guide","← Guide"}, {"force_sync","Update now"},
            {"syncing","Syncing…"}, {"reset_hidden","Reset hidden channels"},
            {"hide_offline","Hide offline channels: "}, {"yes","YES"}, {"no","NO"},
            {"m3u_sources","M3U playlists (unlimited, duplicates removed automatically)"},
            {"epg_sources","EPG / TV guide sources"},
            {"preview","Guide video preview"},
            {"preview_muted","Preview sound: MUTED"}, {"preview_on","Preview sound: ON (%1%)"},
            {"preview_minus","Preview −10%"}, {"preview_plus","Preview +10%"},
            {"preview_note","This setting applies only to the preview; fullscreen playback keeps system volume."},
            {"timezone","Guide time zone"}, {"timezone_label","Time zone:"},
            {"timezone_note","Guide times are shown in this time zone (not the channel's original country time)."},
            {"language","App language"}, {"language_label","Language:"},
            {"language_updated","Language updated."}, {"tz_updated","Time zone updated."},
            {"guide","Guide"}, {"all","All"}, {"favorites","★ Favorites"}, {"categories","CATEGORIES"},
            {"search","Search channel or program..."}, {"no_results","No results. Try another filter."},
            {"channels","Channels"}, {"export","Export backup..."}, {"import","Import backup..."},
            {"backup","Backup"}, {"backup_note","Export or import favorites, settings, URLs and stream health as a text file."},
            {"now","Now"}, {"watch","▶ Watch"}, {"no_epg","No program information available for this channel right now."},
            {"status_active","Channel active"}, {"status_hidden","Offline (hidden after 2 failures)"}, {"status_retry","Offline (automatic retry scheduled)"},
            {"auto","Automatic (system)"}, {"english","English"}, {"french","Français"},
        }},
    };
    const QString l = (lang == "fr") ? "fr" : "en";
    return m.value(l).value(key, m.value("en").value(key, key));
}
