package com.photoalbum.photo_gallery.ui.grid

import java.time.DateTimeException
import java.time.LocalDate

/** English date labels, matching Flutter utils/date_labels.dart. */
object DateLabels {
    val monthNames: List<String> = listOf(
        "January", "February", "March", "April", "May", "June",
        "July", "August", "September", "October", "November", "December",
    )

    val weekdayNames: List<String> = listOf(
        "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday",
    )

    fun monthYearLabel(year: Int, month: Int): String =
        if (month !in 1..12) "$year-$month" else "${monthNames[month - 1]} $year"

    fun daySectionLabel(year: Int, month: Int, day: Int): String {
        if (month !in 1..12) return "$year-$month-$day"
        val padded = "$year-${pad(month)}-${pad(day)}"
        val date = try {
            LocalDate.of(year, month, day)
        } catch (_: DateTimeException) {
            return padded
        }
        val weekday = weekdayNames[date.dayOfWeek.value - 1]
        return "$weekday, ${monthNames[month - 1]} $day, $year"
    }

    /** Turns a date key (year, year-month, or year-month-day) into a label. */
    fun sectionLabel(key: String): String {
        val parts = key.split('-')
        if (parts.size == 1) return parts[0]
        val year = parts[0].toIntOrNull() ?: return key
        val month = parts[1].toIntOrNull() ?: return key
        if (parts.size == 2) return monthYearLabel(year, month)
        val day = parts[2].toIntOrNull() ?: return key
        return daySectionLabel(year, month, day)
    }

    internal fun pad(n: Int): String = n.toString().padStart(2, '0')
}
