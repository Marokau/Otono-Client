#pragma once
#include "SaveGame.hpp"
#include "quest/QuestCatalog.hpp"
namespace archive {
class QuestEngine : public QuestCatalog {
public:
 using QuestCatalog::QuestCatalog;
 bool canStart(const SaveGame&,std::int64_t,const QuestDefinition&,std::int32_t) const;
 bool start(SaveGame&,std::int64_t,const QuestDefinition&,std::int32_t) const;
 bool turnIn(SaveGame&,std::int64_t,const QuestDefinition&) const;
}; }
