#pragma once

#include <QString>

struct DocumentOperationResult
{
    bool success = false;
    QString message;
    bool warningOnly = false;
};
