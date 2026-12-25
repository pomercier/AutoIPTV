package com.tv.autoiptv.data.repository

import java.text.Normalizer
import java.util.Locale

/** Fold case, diacritics and repeated spaces so "tele" matches "Télé Québec". */
fun searchFold(value: String): String =
    Normalizer.normalize(value, Normalizer.Form.NFD)
        .replace(Regex("\\p{M}+"), "")
        .lowercase(Locale.ROOT)
        .replace(Regex("\\s+"), " ")
        .trim()
