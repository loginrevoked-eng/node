#ifndef WIZARDINTRO_HPP
#define WIZARDINTRO_HPP

#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>

#ifndef WIZARD_INTRO_DURATION_MS
#define WIZARD_INTRO_DURATION_MS 3200
#endif

class WizardIntroWidget : public QWidget
{
public:
    explicit WizardIntroWidget(QWidget *parent = nullptr);
    void start();
    void setOnFinished(std::function<void()> cb);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void finish();

    QTimer timer_;
    QElapsedTimer elapsed_;
    std::function<void()> on_finished_;
    bool finished_ = false;
};

#endif // WIZARDINTRO_HPP
