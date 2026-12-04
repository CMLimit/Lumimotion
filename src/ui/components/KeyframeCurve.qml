import QtQuick

Canvas {
    id: curve
    required property var timeline
    required property var clip
    required property string propertyName
    readonly property int revision: timeline.controller.projectRevision
    readonly property real viewStart: timeline.visibleStartMs
    readonly property real viewDuration: timeline.visibleDurationMs
    readonly property real begin: Math.max(viewStart, clip.startMs)
    readonly property real end: Math.min(viewStart + viewDuration, clip.endMs)
    visible: end > begin && (clip.propertyKeys[propertyName]?.length ?? 0) > 1

    onRevisionChanged: if (visible) requestPaint()
    onViewStartChanged: if (visible) requestPaint()
    onViewDurationChanged: if (visible) requestPaint()
    onWidthChanged: if (visible) requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    onClipChanged: if (visible) requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        const pixels = (end - begin) * width / viewDuration
        if (!visible || pixels < 1) return
        const steps = Math.ceil(Math.min(pixels / 3, 3 * (end - begin) / timeline.frameMs))
        const samples = timeline.controller.propertyCurveSamples(clip.id, propertyName, begin, end, steps)
        if (samples.length < 2) return
        const channels = samples[0].length - 1
        const colors = channels >= 3 ? ["#ee8c9a", "#8fdbab", "#9cbcff", timeline.theme.playhead]
            : [timeline.theme.accent, timeline.theme.playhead]
        let low = Infinity, high = -Infinity
        for (const sample of samples) {
            for (let i = 1; i <= channels; ++i) {
                low = Math.min(low, sample[i])
                high = Math.max(high, sample[i])
            }
        }
        ctx.lineWidth = 1.5
        for (let i = 1; i <= channels; ++i) {
            ctx.strokeStyle = colors[i - 1]
            ctx.beginPath()
            for (let n = 0; n < samples.length; ++n) {
                const sample = samples[n]
                const ratio = high > low ? (sample[i] - low) / (high - low) : 0.5
                const x = timeline.xAtTime(sample[0], width)
                const y = height - 4 - ratio * (height - 8)
                if (n === 0) ctx.moveTo(x, y)
                else ctx.lineTo(x, y)
            }
            ctx.stroke()
        }
    }
}
