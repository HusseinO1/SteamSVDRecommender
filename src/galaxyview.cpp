#include "galaxyview.h"

#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QVector3D>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kFovRad = 60.0f * kPi / 180.0f;

QPolygonF makeStar(const QPointF& c, double outer) {
    QPolygonF poly;
    const double inner = outer * 0.42;
    for (int i = 0; i < 10; ++i) {
        const double r = (i % 2 == 0) ? outer : inner;
        const double a = -kPi / 2.0 + i * kPi / 5.0;
        poly << QPointF(c.x() + r * std::cos(a), c.y() + r * std::sin(a));
    }
    return poly;
}
}

GalaxyView::GalaxyView(const VizData& data, QWidget* parent)
    : QWidget(parent, Qt::Window), m_nodes(data.nodes), m_links(data.links) {
    setWindowTitle("Steam Galaxy");
    resize(1000, 700);
    setMouseTracking(true);

    m_searchBar = new QLineEdit(this);
    m_searchBar->setPlaceholderText("Search game to find...");
    m_searchBar->setGeometry(16, 16, 220, 30);
    m_searchBar->setStyleSheet(
        "QLineEdit {"
        "  background-color: rgba(14, 18, 32, 220);"
        "  color: #ffffff;"
        "  border: 1px solid rgba(255, 255, 255, 60);"
        "  border-radius: 6px;"
        "  padding: 4px 10px;"
        "  font-size: 12px;"
        "}"
        "QLineEdit:focus {"
        "  border: 1px solid #ff4455;"
        "}");

    // Center point cloud and scale 95th percentile radius to 70 units
    if (!m_nodes.empty()) {
        double cx = 0, cy = 0, cz = 0;
        for (const auto& n : m_nodes) { cx += n.x; cy += n.y; cz += n.z; }
        cx /= m_nodes.size(); cy /= m_nodes.size(); cz /= m_nodes.size();

        std::vector<float> radii;
        radii.reserve(m_nodes.size());
        for (auto& n : m_nodes) {
            n.x -= static_cast<float>(cx);
            n.y -= static_cast<float>(cy);
            n.z -= static_cast<float>(cz);
            radii.push_back(std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z));
        }

        const size_t k = radii.size() * 95 / 100;
        std::nth_element(radii.begin(), radii.begin() + k, radii.end());
        const float scale = (radii[k] > 1e-9f) ? 70.0f / radii[k] : 1.0f;
        for (auto& n : m_nodes) { n.x *= scale; n.y *= scale; n.z *= scale; }
    }
    m_projected.resize(m_nodes.size());

    connect(m_searchBar, &QLineEdit::textChanged, this, [this](const QString& text) {
        const QString q = text.trimmed();
        m_searchMatchIdx = -1;
        if (!q.isEmpty()) {
            for (size_t i = 0; i < m_nodes.size(); ++i) {
                if (QString::fromStdString(m_nodes[i].name).contains(q, Qt::CaseInsensitive)) {
                    m_searchMatchIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        if (m_searchMatchIdx != -1 && !m_flashTimer.isActive()) {
            m_flashTimer.start(40);
        } else if (m_searchMatchIdx == -1 && m_flashTimer.isActive()) {
            m_flashTimer.stop();
        }
        update();
    });

    connect(&m_flashTimer, &QTimer::timeout, this, [this]() {
        m_flashPhase += 0.2f;
        if (m_flashPhase > 2.0f * kPi) m_flashPhase -= 2.0f * kPi;
        update();
    });
}

void GalaxyView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(5, 7, 14));

    // Camera basis vectors
    const float cp = std::cos(m_pitch), sp = std::sin(m_pitch);
    const QVector3D dir(cp * std::sin(m_yaw), sp, cp * std::cos(m_yaw));
    const QVector3D eye = m_target + dir * m_dist;
    const QVector3D fwd = -dir;
    const QVector3D right = QVector3D::crossProduct(fwd, {0.0f, 1.0f, 0.0f}).normalized();
    const QVector3D up = QVector3D::crossProduct(right, fwd);

    const float focal = (height() * 0.5f) / std::tan(kFovRad * 0.5f);
    const float cx = width() * 0.5f, cy = height() * 0.5f;

    // Project 3D points to 2D
    std::vector<QPointF> backgroundPoints;
    struct RenderItem { int idx; float z; float sx; float sy; };
    std::vector<RenderItem> specialItems;

    for (size_t i = 0; i < m_nodes.size(); ++i) {
        const auto& n = m_nodes[i];
        const QVector3D v(n.x - eye.x(), n.y - eye.y(), n.z - eye.z());
        const float z = QVector3D::dotProduct(v, fwd);

        if (z <= 1.0f) {
            m_projected[i].visible = false;
            continue;
        }

        const float sx = cx + (QVector3D::dotProduct(v, right) * focal / z);
        const float sy = cy - (QVector3D::dotProduct(v, up) * focal / z);
        m_projected[i] = {sx, sy, true};

        const bool isRec = (n.kind == VizNode::Recommended && n.rank <= 25);
        const bool isPlayed = (n.kind == VizNode::Played);
        const bool isMatched = (static_cast<int>(i) == m_searchMatchIdx);

        if (isRec || isPlayed || isMatched) {
            specialItems.push_back({static_cast<int>(i), z, sx, sy});
        } else {
            if (sx >= 0 && sx <= width() && sy >= 0 && sy <= height()) {
                backgroundPoints.push_back(QPointF(sx, sy));
            }
        }
    }

    // Background games
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(QColor(130, 140, 165, 70), 1.5f));
    if (!backgroundPoints.empty()) {
        p.drawPoints(backgroundPoints.data(), static_cast<int>(backgroundPoints.size()));
    }
    p.setRenderHint(QPainter::Antialiasing, true);

    // Connecting lines
    for (const auto& link : m_links) {
        if (link.from < 0 || link.from >= static_cast<int>(m_projected.size()) ||
            link.to < 0   || link.to >= static_cast<int>(m_projected.size())) continue;

        if (m_nodes[link.from].rank > 25) continue;
        if (!m_projected[link.from].visible || !m_projected[link.to].visible) continue;

        const QPointF pFrom(m_projected[link.from].x, m_projected[link.from].y);
        const QPointF pTo(m_projected[link.to].x, m_projected[link.to].y);
        const bool hot = (m_hoverIdx == link.from || m_hoverIdx == link.to);

        QLinearGradient grad(pFrom, pTo);
        grad.setColorAt(0.0, QColor(255, 205, 40, hot ? 255 : 120));
        grad.setColorAt(1.0, QColor(50, 240, 110, hot ? 255 : 120));

        p.setPen(QPen(QBrush(grad), hot ? 2.5f : 1.2f));
        p.drawLine(pFrom, pTo);

        if (hot && !link.sharedTag.empty()) {
            p.setPen(QColor(230, 240, 255, 220));
            p.drawText(QPointF((pFrom.x() + pTo.x()) * 0.5f + 4, (pFrom.y() + pTo.y()) * 0.5f - 4),
                       QString::fromStdString(link.sharedTag));
        }
    }

    // Sort special items back-to-front
    std::sort(specialItems.begin(), specialItems.end(), [](const auto& a, const auto& b) {
        return a.z > b.z;
    });

    const float pulse = 0.5f + 0.5f * std::sin(m_flashPhase);

    for (const auto& item : specialItems) {
        const auto& n = m_nodes[item.idx];
        const bool isRec = (n.kind == VizNode::Recommended);
        const bool isHovered = (item.idx == m_hoverIdx);
        const bool isMatched = (item.idx == m_searchMatchIdx);

        const float baseSize = isRec ? 10.0f : (isMatched ? 8.0f : 6.0f);
        const float r = std::clamp(baseSize * focal / item.z, isRec ? 7.0f : 4.0f, 22.0f);
        const QPointF center(item.sx, item.sy);

        if (isMatched) {
            const float beaconRadius = r + 4.0f + 14.0f * pulse;
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(255, 40, 60, static_cast<int>(200 * (1.0f - pulse))), 2.0f));
            p.drawEllipse(center, beaconRadius, beaconRadius);

            p.setBrush(QColor(255, static_cast<int>(50 + 100 * pulse), static_cast<int>(50 + 100 * pulse)));
            p.setPen(QPen(Qt::white, 1.5f));
            p.drawEllipse(center, r * 1.2f, r * 1.2f);
            continue;
        }

        if (isRec) {
            p.setBrush(isHovered ? Qt::white : QColor(255, 205, 40));
            p.setPen(QPen(QColor(60, 40, 0, 200), 1.0f));
            p.drawPolygon(makeStar(center, r * (isHovered ? 1.3f : 1.0f)));
        } else {
            p.setBrush(isHovered ? Qt::white : QColor(50, 240, 110));
            p.setPen(QPen(QColor(10, 40, 20, 200), 1.0f));
            p.drawEllipse(center, r * (isHovered ? 1.3f : 1.0f), r * (isHovered ? 1.3f : 1.0f));
        }
    }

    // Hover / search tooltip
    const int activeInfoIdx = (m_hoverIdx >= 0) ? m_hoverIdx : m_searchMatchIdx;
    if (activeInfoIdx >= 0 && activeInfoIdx < static_cast<int>(m_nodes.size()) && m_projected[activeInfoIdx].visible) {
        const auto& n = m_nodes[activeInfoIdx];
        QString title = QString::fromStdString(n.name);
        QString sub;
        if (activeInfoIdx == m_searchMatchIdx) sub = "Search Match";
        else if (n.kind == VizNode::Recommended) sub = QString("Rec #%1 (%2%)").arg(n.rank).arg(n.score * 100.0, 0, 'f', 0);
        else if (n.kind == VizNode::Played) sub = "Played Game";

        const QFontMetrics fm(p.font());
        const int w = std::max(fm.horizontalAdvance(title), fm.horizontalAdvance(sub)) + 16;
        const int h = sub.isEmpty() ? (fm.height() + 10) : (fm.height() * 2 + 12);
        const QRectF box(m_projected[activeInfoIdx].x + 12, m_projected[activeInfoIdx].y - h / 2.0, w, h);

        p.setPen(QPen(QColor(255, 255, 255, 120), 1.0f));
        p.setBrush(QColor(12, 16, 28, 240));
        p.drawRoundedRect(box, 5, 5);

        p.setPen(Qt::white);
        p.drawText(QPointF(box.left() + 8, box.top() + fm.ascent() + 4), title);
        if (!sub.isEmpty()) {
            QColor subColor = QColor(100, 255, 150);
            if (activeInfoIdx == m_searchMatchIdx) subColor = QColor(255, 80, 90);
            else if (n.kind == VizNode::Recommended) subColor = QColor(255, 210, 60);

            p.setPen(subColor);
            p.drawText(QPointF(box.left() + 8, box.top() + fm.ascent() + fm.height() + 6), sub);
        }
    }
}

void GalaxyView::mousePressEvent(QMouseEvent* e) {
    m_lastMouse = e->position();
}

void GalaxyView::mouseMoveEvent(QMouseEvent* e) {
    const QPointF delta = e->position() - m_lastMouse;
    m_lastMouse = e->position();

    if (e->buttons() & Qt::LeftButton) {
        m_yaw -= static_cast<float>(delta.x() * 0.005f);
        m_pitch = std::clamp(m_pitch + static_cast<float>(delta.y() * 0.005f), -1.5f, 1.5f);
        update();
    } else if (e->buttons() & (Qt::RightButton | Qt::MiddleButton)) {
        const float s = (2.0f * m_dist * std::tan(kFovRad * 0.5f)) / height();
        const float cp = std::cos(m_pitch), sp = std::sin(m_pitch);
        const QVector3D fwd = -QVector3D(cp * std::sin(m_yaw), sp, cp * std::cos(m_yaw));
        const QVector3D right = QVector3D::crossProduct(fwd, {0.0f, 1.0f, 0.0f}).normalized();
        const QVector3D up = QVector3D::crossProduct(right, fwd);

        m_target += up * (delta.y() * s) - right * (delta.x() * s);
        update();
    } else {
        int bestIdx = -1;
        float bestDistSq = 16.0f * 16.0f;

        for (size_t i = 0; i < m_projected.size(); ++i) {
            if (!m_projected[i].visible) continue;
            float dx = m_projected[i].x - static_cast<float>(e->position().x());
            float dy = m_projected[i].y - static_cast<float>(e->position().y());
            float distSq = dx * dx + dy * dy;

            if (m_nodes[i].kind != VizNode::Candidate || static_cast<int>(i) == m_searchMatchIdx) distSq *= 0.35f;

            if (distSq < bestDistSq) {
                bestDistSq = distSq;
                bestIdx = static_cast<int>(i);
            }
        }

        if (bestIdx != m_hoverIdx) {
            m_hoverIdx = bestIdx;
            update();
        }
    }
}

void GalaxyView::wheelEvent(QWheelEvent* e) {
    m_dist = std::clamp(m_dist - e->angleDelta().y() * 0.08f, 10.0f, 800.0f);
    update();
}

void GalaxyView::leaveEvent(QEvent*) {
    if (m_hoverIdx != -1) {
        m_hoverIdx = -1;
        update();
    }
}