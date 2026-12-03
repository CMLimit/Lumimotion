import QtQuick

ShaderEffect {
    property var inputImage: null
    property var originalImage: null
    property int operation: 0
    property real brightness: 0
    property real contrast: 0
    property real strength: 0
    property color glowColor: "white"
    property vector2d sampleStep: Qt.vector2d(0, 0)
    property vector4d motionBefore: Qt.vector4d(0, 0, 0, 1)
    property vector4d motionAfter: Qt.vector4d(0, 0, 0, 1)
    property vector4d motionFactors: Qt.vector4d(1, 1, 0.5, 12)
    property vector4d motionArea: Qt.vector4d(1, 1, 0, 0)
    property vector2d shakeOffset: Qt.vector2d(0, 0)
    property vector4d waveGeometry: Qt.vector4d(1, 0, 0, 0)
    property real wavePhase: 0
    fragmentShader: "qrc:/shaders/layereffect.frag.qsb"
}
