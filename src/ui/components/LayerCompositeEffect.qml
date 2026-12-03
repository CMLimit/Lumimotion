import QtQuick

ShaderEffect {
    property var foreground: null
    property var backdrop: null
    property var matte: null
    property int blendMode: 0
    property int matteMode: 0
    property int matteAvailable: matte ? 1 : 0
    property vector2d featherStep: Qt.vector2d(0, 0)
    fragmentShader: "qrc:/shaders/layercomposite.frag.qsb"
}
