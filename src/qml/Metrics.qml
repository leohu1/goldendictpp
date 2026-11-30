pragma Singleton

import QtQuick

// Shared spacing/size tokens so every surface uses the same rhythm.
QtObject {
    // Controls
    readonly property int controlHeight: 28
    readonly property int controlRadius: 7
    readonly property int controlPaddingX: 15

    // Cards / rows
    readonly property int cardRadius: 10
    readonly property int cardGap: 8
    readonly property int rowPaddingX: 14
    readonly property int rowMinHeight: 52
    readonly property int hintGap: 4

    // Page scaffolding
    readonly property int pageMarginX: 24
    readonly property int pageMarginTop: 22
    readonly property int sectionGap: 10

    // Settings navigation
    readonly property int navWidth: 196
    readonly property int navRowHeight: 32
    readonly property int navRowRadius: 7
    readonly property int navRowInsetX: 10
    readonly property int navPaddingX: 16

    // Lists (history / favorites)
    readonly property int listRowHeight: 44
    readonly property int listRowGap: 6
    readonly property int listRowRadius: 10

    // Toolbar / sidebar
    readonly property int toolbarControlSpacing: 2
    readonly property int sidebarTopPadding: 8
    readonly property int sidebarRowHeight: 32
    readonly property int sidebarRowRadius: 7

    // Misc spacing steps
    readonly property int gapXs: 4
    readonly property int gapS: 6
    readonly property int gapM: 8
    readonly property int gapL: 12
    readonly property int gapXl: 16
}
