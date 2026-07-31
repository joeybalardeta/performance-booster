#pragma once

/* Fixed-size ring buffer of recent metric samples, sized for the dashboard
 * graphs. Feeds ImGui::PlotLines directly via values() + offset(). */
struct History {
    static constexpr int kSize = 120;

    float m_data[kSize] = {};
    int   m_head        = 0;

    void         push(float v) { m_data[m_head] = v; m_head = (m_head + 1) % kSize; }
    const float* values() const { return m_data; }
    int          offset() const { return m_head; }
};
