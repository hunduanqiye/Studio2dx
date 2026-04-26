#pragma once

#include <QString>

struct DocumentState
{
    bool isOpen = false;
    bool isDirty = false;
    QString currentFilePath;
};
