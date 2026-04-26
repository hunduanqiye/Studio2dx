#pragma once

#include "modules/document/document_state.h"

class DocumentModule
{
public:
    DocumentModule();

    const DocumentState &state() const;
    bool hasOpenDocument() const;
    bool isDirty() const;
    QString currentFilePath() const;

    void clear();

private:
    DocumentState state_;
};
