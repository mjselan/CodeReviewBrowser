#pragma once

#include <QObject>

class ThemeManager : public QObject {
    Q_OBJECT

public:
    enum class Mode { System, Light, Dark };
    Q_ENUM(Mode)

    explicit ThemeManager(QObject *parent = nullptr);

    Mode mode() const { return m_mode; }
    void setMode(Mode mode);
    void apply() const;

signals:
    void modeChanged(Mode mode);

private:
    Mode m_mode = Mode::System;
};
