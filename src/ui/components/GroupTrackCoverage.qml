import QtQuick

Canvas {
    id: coverage
    objectName: "groupTrackCoverage"
    required property var spans
    required property real viewStart
    required property real viewDuration
    required property color accent

    onSpansChanged: requestPaint()
    onViewStartChanged: requestPaint()
    onViewDurationChanged: requestPaint()
    onAccentChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onAvailableChanged: if (available) requestPaint()
    onPaint: {
        const ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        if (!(viewDuration > 0) || !spans.length) return
        const scale = width / viewDuration
        const top = Math.round(height * 0.29)
        const tall = Math.max(2, Math.round(height * 0.42))
        const edges = []
        const viewEnd = viewStart + viewDuration
        let first = 0, end = spans.length
        while (first < end) {
            const middle = Math.floor((first + end) / 2)
            if (spans[middle][1] <= viewStart) first = middle + 1
            else end = middle
        }
        for (let i = first; i < spans.length; ++i) {
            const span = spans[i]
            if (span[0] >= viewEnd) break
            const left = Math.max(0, (span[0] - viewStart) * scale)
            const right = Math.min(width, (span[1] - viewStart) * scale)
            ctx.fillStyle = Qt.alpha(accent, 0.25 + Math.min(4, span[2] - 1) * 0.08)
            ctx.fillRect(left, top, right - left, tall)
            if (span[0] >= viewStart && (!edges.length || left - edges[edges.length - 1] >= 2)) edges.push(left)
            if (span[1] <= viewEnd && (!edges.length || right - edges[edges.length - 1] >= 2)) edges.push(right)
        }
        ctx.fillStyle = Qt.alpha(accent, 0.45)
        for (const edge of edges) ctx.fillRect(Math.floor(Math.min(width - 1, edge)), top, 1, tall)
    }
}
