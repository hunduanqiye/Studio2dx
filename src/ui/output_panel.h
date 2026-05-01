#pragma once

#include <QWidget>

class QPushButton;
class QTextEdit;

class OutputPanel : public QWidget
{
public:
    explicit OutputPanel(QWidget *parent = nullptr);

    QPushButton *copyButton() const;
    QPushButton *clearButton() const;
    QTextEdit *textEdit() const;

private:
    QPushButton *copy_button_ = nullptr;
    QPushButton *clear_button_ = nullptr;
    QTextEdit *text_edit_ = nullptr;
};
