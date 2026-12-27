package com.muchq.games.wordchains

import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

/** A daily puzzle's identity: the player's local day, and the difficulty. */
data class DailyChallenge(val day: LocalDate, val difficulty: Difficulty) {
    val storageKey: String get() = "$day.${difficulty.letterCount}"

    companion object {
        fun on(now: Instant, zone: ZoneId, difficulty: Difficulty) =
            DailyChallenge(now.atZone(zone).toLocalDate(), difficulty)
    }
}
