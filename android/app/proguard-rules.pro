# ============================================================================
# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
# See LICENSE and NOTICE in the repository root.
# ============================================================================

-keepclassmembers class com.moonknight.nrfwtrainer.AndroidBridge {
    @android.webkit.JavascriptInterface <methods>;
}
-keep class com.moonknight.nrfwtrainer.Provenance { *; }
