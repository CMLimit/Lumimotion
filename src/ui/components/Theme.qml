import QtQuick

QtObject {
    readonly property color frame: "#1a252e"
    readonly property color panel: "#23313c"
    readonly property color panelDeep: "#17232c"
    readonly property color stage: "#14202a"
    readonly property color raised: "#2a3a46"
    readonly property color stroke: "#3a4c59"
    readonly property color hover: "#344956"
    readonly property color pressed: "#405862"
    readonly property color disabled: "#82939f"
    readonly property color muted: "#a8bac5"
    readonly property color foreground: "#edf4f6"
    readonly property color accent: "#8de5ce"
    readonly property color accentInk: "#17332e"
    readonly property color selected: "#2d494a"
    readonly property color playhead: "#f1c886"
    readonly property color beat: "#efaee0"
    readonly property color danger: "#ffb0ab"
    readonly property color clip: "#33535a"
    readonly property color cameraClip: "#47476a"
    readonly property color cameraInk: "#c4bef5"
    readonly property color audioClip: "#654b34"
    readonly property color audioInk: "#f4c98f"
    readonly property color mediaTrack: "#1b3037"
    readonly property color cameraTrack: "#2d2d45"
    readonly property color audioTrack: "#3b3027"

    function clipColor(type) { return type === "camera" ? cameraClip : type === "audio" ? audioClip : clip }
    function clipInk(type) { return type === "camera" ? cameraInk : type === "audio" ? audioInk : accent }
    function trackColor(type, isSelected) {
        if (type === "group") return isSelected ? selected : panelDeep
        const base = type === "camera" ? cameraTrack : type === "audio" ? audioTrack : mediaTrack
        return isSelected ? Qt.lighter(base, 1.3) : base
    }

    readonly property int panelHeaderHeight: 44
    readonly property int headingSize: 15
    readonly property int panelMargin: 14
    readonly property int controlRadius: 6
    readonly property string displayFont: "Segoe UI"
}
