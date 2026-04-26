#include "modules/document/document_module.h"

DocumentModule::DocumentModule() = default;

const DocumentState &DocumentModule::state() const
{
    return state_;
}

bool DocumentModule::hasOpenDocument() const
{
    return state_.isOpen;
}

bool DocumentModule::isDirty() const
{
    return state_.isDirty;
}

QString DocumentModule::currentFilePath() const
{
    return state_.currentFilePath;
}

void DocumentModule::clear()
{
    state_ = DocumentState{};
}
