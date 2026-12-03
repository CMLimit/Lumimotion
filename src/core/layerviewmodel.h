#pragma once
#include <QAbstractListModel>
#include <QVariantMap>
#include <algorithm>

class LayerViewModel final : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "modelData"}}; }
    QVariant data(const QModelIndex &index, int role) const override {
        return role == Qt::UserRole && index.isValid() && index.row() < m_rows.size() ? m_rows.at(index.row()) : QVariant();
    }
    const QVariantList &rows() const { return m_rows; }
    void updateRow(int row, const QVariant &data) {
        if (m_rows.at(row) == data) return;
        m_rows[row] = data;
        emit dataChanged(index(row), index(row), {Qt::UserRole});
    }
    void update(QVariantList rows, const char *identity = "id") {
        const auto id = [identity](const QVariant &row) { return row.toMap().value(QLatin1String(identity)); };
        const int oldSize = int(m_rows.size()), newSize = int(rows.size());
        const int commonSize = std::min(oldSize, newSize);
        int firstChanged = 0;
        while (firstChanged < commonSize && id(rows.at(firstChanged)) == id(m_rows.at(firstChanged))) ++firstChanged;
        const int delta = newSize - oldSize;
        const int oldSuffix = firstChanged + std::max(0, -delta);
        const int newSuffix = firstChanged + std::max(0, delta);
        bool unchangedSuffix = true;
        for (int offset = 0; offset < oldSize - oldSuffix; ++offset) {
            if (id(m_rows.at(oldSuffix + offset)) != id(rows.at(newSuffix + offset))) {
                unchangedSuffix = false;
                break;
            }
        }
        if (!unchangedSuffix) {
            beginResetModel();
            m_rows = std::move(rows);
            endResetModel();
            return;
        }
        // Keep existing delegates attached when a contiguous block is inserted or removed.
        if (delta > 0) {
            beginInsertRows({}, firstChanged, firstChanged + delta - 1);
            for (int i = firstChanged; i < firstChanged + delta; ++i) m_rows.insert(i, rows.at(i));
            endInsertRows();
        } else if (delta < 0) {
            beginRemoveRows({}, firstChanged, firstChanged - delta - 1);
            m_rows.remove(firstChanged, -delta);
            endRemoveRows();
        }
        for (int i = 0; i < newSize; ++i) updateRow(i, rows.at(i));
    }

private:
    QVariantList m_rows;
};
