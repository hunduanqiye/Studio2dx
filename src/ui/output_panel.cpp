#include "ui/output_panel.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>

OutputPanel::OutputPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *actionRow = new QHBoxLayout();
    actionRow->setContentsMargins(0, 0, 0, 0);
    actionRow->setSpacing(6);

    copy_button_ = new QPushButton(tr("Copy"), this);
    clear_button_ = new QPushButton(tr("Clear"), this);
    actionRow->addWidget(copy_button_, 0);
    actionRow->addWidget(clear_button_, 0);
    actionRow->addStretch(1);

    text_edit_ = new QTextEdit(this);
    text_edit_->setReadOnly(true);
    text_edit_->setAcceptRichText(false);
    text_edit_->setContextMenuPolicy(Qt::CustomContextMenu);

    layout->addLayout(actionRow);
    layout->addWidget(text_edit_, 1);
}

QPushButton *OutputPanel::copyButton() const
{
    return copy_button_;
}

QPushButton *OutputPanel::clearButton() const
{
    return clear_button_;
}

QTextEdit *OutputPanel::textEdit() const
{
    return text_edit_;
}
