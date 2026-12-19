#include "viewerstate.h"

#include <QtGlobal>

namespace {
const double kZoomLevels[] = {1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0};
constexpr int kZoomCount = int(sizeof(kZoomLevels) / sizeof(kZoomLevels[0]));
}

ViewerState::ViewerState(int count) : m_count(qMax(0, count)) {}

void ViewerState::setCount(int count)
{
    m_count = qMax(0, count);
    if (m_count == 0)
        m_index = 0;
    else if (m_index >= m_count)
        m_index = m_count - 1;
}

void ViewerState::setIndex(int index)
{
    if (m_count <= 0) {
        m_index = 0;
        return;
    }
    m_index = qBound(0, index, m_count - 1);
}

bool ViewerState::next()
{
    if (m_count <= 0)
        return false;
    m_index = (m_index + 1) % m_count;
    return true;
}

bool ViewerState::previous()
{
    if (m_count <= 0)
        return false;
    m_index = (m_index - 1 + m_count) % m_count;
    return true;
}

bool ViewerState::first()
{
    if (m_count <= 0)
        return false;
    m_index = 0;
    return true;
}

bool ViewerState::last()
{
    if (m_count <= 0)
        return false;
    m_index = m_count - 1;
    return true;
}

double ViewerState::zoom() const
{
    return kZoomLevels[m_zoomIndex];
}

bool ViewerState::zoomIn()
{
    if (m_zoomIndex >= kZoomCount - 1)
        return false;
    m_zoomIndex++;
    return true;
}

bool ViewerState::zoomOut()
{
    if (m_zoomIndex <= 0)
        return false;
    m_zoomIndex--;
    return true;
}

void ViewerState::resetZoom()
{
    m_zoomIndex = 0;
}

void ViewerState::rotateLeft()
{
    m_turns = normalizeQuarterTurns(m_turns - 1);
}

void ViewerState::rotateRight()
{
    m_turns = normalizeQuarterTurns(m_turns + 1);
}

int ViewerState::normalizeQuarterTurns(int turns)
{
    return ((turns % 4) + 4) % 4;
}
