#pragma once

#include <QString>

struct ProjectOperationResult
{
    bool success = false;
    QString message;
    bool warningOnly = false;
};
