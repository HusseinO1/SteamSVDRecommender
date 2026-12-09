#pragma once
#include <QLineEdit>
#include <QPointF>
#include <QTimer>
#include <QVector3D>
#include <QWidget>
#include <vector>
#include "Vizdata.h"

class GalaxyView : public QWidget {
    Q_OBJECT
public:
    explicit GalaxyView(const VizData& data, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct ProjectedPoint {
        float x = 0.0f;
        float y = 0.0f;
        bool visible = false;
    };

    std::vector<VizNode> m_nodes;
    std::vector<VizLink> m_links;
    std::vector<ProjectedPoint> m_projected;
    QVector3D m_target = {0.0f, 0.0f, 0.0f};
    float m_yaw = 0.6f;
    float m_pitch = 0.35f;
    float m_dist = 140.0f;
    QPointF m_lastMouse;
    int m_hoverIdx = -1;

    QLineEdit* m_searchBar = nullptr;
    int m_searchMatchIdx = -1;
    QTimer m_flashTimer;
    float m_flashPhase = 0.0f;
};