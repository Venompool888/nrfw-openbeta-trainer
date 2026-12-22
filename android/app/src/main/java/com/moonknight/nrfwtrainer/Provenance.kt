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

/**
 * Immutable authorship and anti-resale provenance constants.
 * Must remain intact in all builds and derivative works.
 */
object Provenance {
    const val AUTHOR_DISPLAY = "MoonKnight (Venompool888 / venompool)"
    const val LICENSE_SUMMARY = "Non-Commercial Attribution License — 100% Free / Not For Sale"
    const val GITHUB_URL = "https://github.com/Venompool888/nrfw-openbeta-trainer"
    const val QUARK_TRAINER_URL = "https://pan.quark.cn/s/f2975fac53da"
    const val DEFAULT_PORT = 27588
    const val MDNS_PORT = 5353
    const val MDNS_MULTICAST_ADDR = "224.0.0.251"
    const val MDNS_SERVICE_TYPE = "_nrfw-trainer._tcp."
    const val MDNS_SERVICE_FQDN = "_nrfw-trainer._tcp.local."
    const val VIRTUAL_ORIGIN = "https://nrfw.local"
}
