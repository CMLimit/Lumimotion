#include "fontcatalog.h"

#include <QFontDatabase>
#include <QGuiApplication>
#include <QLocale>
#include <QRawFont>
#include <algorithm>

namespace {
using WritingSystem = QFontDatabase::WritingSystem;

QString sampleFor(WritingSystem system) {
    switch (system) {
    case QFontDatabase::Latin: return QStringLiteral("Aa Bb Cc");
    case QFontDatabase::SimplifiedChinese: return QStringLiteral("字体预览");
    case QFontDatabase::TraditionalChinese: return QStringLiteral("字體預覽");
    case QFontDatabase::Japanese: return QStringLiteral("あア 日本語");
    case QFontDatabase::Korean: return QStringLiteral("한글 글꼴");
    case QFontDatabase::Symbol: return QStringLiteral("★ ♫ ◆");
    default: return QFontDatabase::writingSystemSample(system);
    }
}

bool covers(const QRawFont &font, const QString &sample) {
    const auto characters = sample.toUcs4();
    return !characters.isEmpty() && std::all_of(characters.cbegin(), characters.cend(), [&font](uint character) {
        return QChar::isSpace(character) || font.supportsCharacter(character);
    });
}
}

FontCatalog::FontCatalog(QObject *parent) : QObject(parent) {
    connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, this, [this] {
        m_samples.clear();
        emit databaseChanged();
    });
}

QStringList FontCatalog::families() const {
    return QFontDatabase::families();
}

int FontCatalog::sampleScript(const QString &text) const {
    QHash<QChar::Script, int> counts;
    QChar::Script dominant = QChar::Script_Unknown;
    int most = 0;
    for (uint character : text.left(256).toUcs4()) {
        auto script = QChar::script(character);
        if (script == QChar::Script_Common || script == QChar::Script_Inherited || script == QChar::Script_Unknown)
            continue;
        if (script == QChar::Script_Katakana) script = QChar::Script_Hiragana;
        const int count = ++counts[script];
        if (count > most) {
            most = count;
            dominant = script;
        }
    }
    if (dominant == QChar::Script_Han && counts.contains(QChar::Script_Hiragana))
        return QChar::Script_Hiragana;
    if (dominant == QChar::Script_Han && counts.contains(QChar::Script_Hangul))
        return QChar::Script_Hangul;
    return dominant;
}

QString FontCatalog::previewSample(const QString &family, int script) {
    auto &samples = m_samples[family];
    if (auto found = samples.constFind(script); found != samples.cend()) return found.value();
    QFont selected(family);
    selected.setPixelSize(22);
    selected.setStyleStrategy(QFont::NoFontMerging);
    const auto raw = QRawFont::fromFont(selected);
    QString best;
    int bestRank = 10;
    const bool traditional = QLocale::system().script() == QLocale::TraditionalHanScript;
    if (raw.isValid()) {
        const auto systems = QFontDatabase::writingSystems(family);
        for (auto system : systems) {
            auto sample = sampleFor(system);
            if (!covers(raw, sample)) sample = QFontDatabase::writingSystemSample(system);
            if (!covers(raw, sample)) continue;
            const auto sampleLanguage = sampleScript(sample);
            const bool han = system == QFontDatabase::SimplifiedChinese || system == QFontDatabase::TraditionalChinese;
            const bool otherEastAsian = system == QFontDatabase::Japanese || system == QFontDatabase::Korean;
            int rank = system == QFontDatabase::Latin ? 5 : 6;
            if (han) rank = (traditional == (system == QFontDatabase::TraditionalChinese)) ? 2 : 3;
            if (otherEastAsian) rank = 1;
            if (script != QChar::Script_Unknown && script == sampleLanguage) {
                if (!han) rank = 0;
                else rank = (traditional == (system == QFontDatabase::TraditionalChinese)) ? 0 : 1;
            }
            if (rank < bestRank) {
                best = sample;
                bestRank = rank;
            }
        }
        if (best.isEmpty()) {
            for (const auto &sample : {QStringLiteral("😀 😃 😀"), QStringLiteral("★ ♫ ◆"), QStringLiteral("\uf04a \uf04b \uf04c"),
                                      QStringLiteral("Aa Bb Cc")}) {
                if (covers(raw, sample)) { best = sample; break; }
            }
        }
    }
    samples.insert(script, best);
    return best;
}
