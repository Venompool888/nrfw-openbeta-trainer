// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

enum class OutdatedSide {
    NONE,
    MOBILE,
    TRAINER,
    UNKNOWN
}

data class VersionCheckResult(
    val compatible: Boolean,
    val mobileVersion: String,
    val trainerVersion: String,
    val outdatedSide: OutdatedSide,
    val targetVersion: String
)

/**
 * Strict SemVer 2.0 compatibility checker matching C++ UpdateManager::CompareSemVer
 * and web/shared/version.js. Strips leading 'v'/'V' and '+build' metadata (e.g. dev git SHA).
 */
object VersionCompat {
    private val SEMVER_REGEX = Regex("^(\\d+)\\.(\\d+)\\.(\\d+)(?:\\.(\\d+))?(?:-([0-9A-Za-z.-]+))?$")
    private val DIGITS_REGEX = Regex("^\\d+$")

    private data class ParsedVersion(
        val raw: String,
        val nums: LongArray,
        val prerelease: String
    )

    fun normalizeVersion(raw: String?): String {
        if (raw.isNullOrBlank()) return ""
        var s = raw.trim()
        if (s.startsWith('v', ignoreCase = true)) {
            s = s.substring(1).trim()
        }
        val plusIdx = s.indexOf('+')
        if (plusIdx >= 0) {
            s = s.substring(0, plusIdx).trim()
        }
        return s
    }

    private fun parse(raw: String?): ParsedVersion? {
        val norm = normalizeVersion(raw)
        if (norm.isEmpty()) return null
        val m = SEMVER_REGEX.matchEntire(norm) ?: return null
        val nums = longArrayOf(
            m.groupValues[1].toLongOrNull() ?: 0L,
            m.groupValues[2].toLongOrNull() ?: 0L,
            m.groupValues[3].toLongOrNull() ?: 0L,
            m.groupValues[4].toLongOrNull() ?: 0L
        )
        return ParsedVersion(raw = norm, nums = nums, prerelease = m.groupValues[5])
    }

    fun compareSemVer(a: String?, b: String?): Int? {
        val pa = parse(a) ?: return null
        val pb = parse(b) ?: return null

        for (i in 0 until 4) {
            if (pa.nums[i] != pb.nums[i]) {
                return if (pa.nums[i] < pb.nums[i]) -1 else 1
            }
        }

        if (pa.prerelease.isEmpty() && pb.prerelease.isEmpty()) return 0
        if (pa.prerelease.isEmpty()) return 1
        if (pb.prerelease.isEmpty()) return -1

        val tokA = pa.prerelease.split('.')
        val tokB = pb.prerelease.split('.')
        val count = minOf(tokA.size, tokB.size)
        for (i in 0 until count) {
            val ta = tokA[i]
            val tb = tokB[i]
            if (ta == tb) continue
            val isNumA = DIGITS_REGEX.matches(ta)
            val isNumB = DIGITS_REGEX.matches(tb)
            if (isNumA && isNumB) {
                val na = ta.toLongOrNull() ?: 0L
                val nb = tb.toLongOrNull() ?: 0L
                if (na != nb) return if (na < nb) -1 else 1
            } else if (isNumA != isNumB) {
                return if (isNumA) -1 else 1
            } else {
                val cmp = ta.compareTo(tb)
                if (cmp != 0) return if (cmp < 0) -1 else 1
            }
        }
        return when {
            tokA.size < tokB.size -> -1
            tokA.size > tokB.size -> 1
            else -> 0
        }
    }

    fun check(mobileRaw: String?, trainerRaw: String?): VersionCheckResult {
        val mobileVersion = normalizeVersion(mobileRaw)
        val trainerVersion = normalizeVersion(trainerRaw)
        val mp = parse(mobileVersion)
        val tp = parse(trainerVersion)

        if (mp != null && tp != null && mobileVersion.equals(trainerVersion, ignoreCase = true)) {
            return VersionCheckResult(
                compatible = true,
                mobileVersion = mobileVersion,
                trainerVersion = trainerVersion,
                outdatedSide = OutdatedSide.NONE,
                targetVersion = trainerVersion
            )
        }

        val outdated: OutdatedSide
        val target: String
        when {
            trainerVersion.isEmpty() && mobileVersion.isNotEmpty() -> {
                outdated = OutdatedSide.TRAINER
                target = mobileVersion
            }
            mobileVersion.isEmpty() && trainerVersion.isNotEmpty() -> {
                outdated = OutdatedSide.MOBILE
                target = trainerVersion
            }
            else -> {
                val cmp = compareSemVer(mobileVersion, trainerVersion)
                when {
                    cmp != null && cmp < 0 -> {
                        outdated = OutdatedSide.MOBILE
                        target = trainerVersion
                    }
                    cmp != null && cmp > 0 -> {
                        outdated = OutdatedSide.TRAINER
                        target = mobileVersion
                    }
                    else -> {
                        outdated = OutdatedSide.UNKNOWN
                        target = trainerVersion.ifEmpty { mobileVersion }
                    }
                }
            }
        }

        return VersionCheckResult(
            compatible = false,
            mobileVersion = mobileVersion,
            trainerVersion = trainerVersion,
            outdatedSide = outdated,
            targetVersion = target
        )
    }
}
