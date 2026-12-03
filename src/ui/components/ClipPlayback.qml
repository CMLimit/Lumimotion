import QtQuick
import QtMultimedia

VideoOutput {
    id: output
    objectName: "mediaPlayback"
    required property var controller
    required property var clip
    readonly property real timeMs: controller.previewTimeMs
    readonly property bool inRange: timeMs >= clip.startMs && timeMs < clip.endMs
    readonly property bool enabledClip: clip.effectiveVisible && !clip.missing
    readonly property bool timelinePlaying: controller.playing
    readonly property int targetPosition: enabledClip && inRange
        ? Math.max(0, Math.floor(timeMs - clip.mediaOriginMs)) : -1
    readonly property int sourcePosition: player.position
    property bool silent: false
    fillMode: VideoOutput.Stretch

    function updatePlayback() {
        const target = targetPosition
        if (target < 0) { player.pause(); return }
        if (!player.seekable && target > 0) return
        if (player.mediaStatus === MediaPlayer.EndOfMedia && player.duration > 0 && target >= player.duration - 10) return
        if (player.seekable && Math.abs(player.position - target) > (timelinePlaying && player.playing ? 160 : 0))
            player.position = target
        if (timelinePlaying) player.play()
        else player.pause()
    }

    Timer { id: playbackSync; interval: 0; onTriggered: output.updatePlayback() }
    onTargetPositionChanged: playbackSync.restart()
    onTimelinePlayingChanged: playbackSync.restart()
    MediaPlayer {
        id: player
        source: output.enabledClip && output.timeMs >= output.clip.startMs - 750 && output.timeMs < output.clip.endMs + 250
            ? output.clip.sourceUrl : ""
        videoOutput: output.clip.type === "video" ? output : null
        audioOutput: AudioOutput {
            objectName: "clipAudioOutput"
            muted: output.silent || !output.clip.mediaHasAudio || output.clip.audioMuted || !output.enabledClip || !output.inRange
            volume: {
                const revision = output.controller.projectRevision
                const time = output.timelinePlaying && player.playing ? player.position + output.clip.mediaOriginMs : output.timeMs
                return output.clip.mediaHasAudio ? output.controller.audioGainAtTime(output.clip.id, time) : 1
            }
        }
        onSeekableChanged: playbackSync.restart()
        onMediaStatusChanged: if (mediaStatus === MediaPlayer.LoadedMedia) playbackSync.restart()
    }
}
