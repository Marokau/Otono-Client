#include "QuestEngine.hpp"
namespace archive {
bool QuestEngine::canStart(const SaveGame&save,std::int64_t character,const QuestDefinition&q,std::int32_t level)const{if(!q.supported||level<q.minimumLevel||save.questState(character,q.id)!=0)return false;return!q.prerequisite||save.questState(character,q.prerequisite->first)==q.prerequisite->second;}
bool QuestEngine::start(SaveGame&save,std::int64_t character,const QuestDefinition&q,std::int32_t level)const{if(!canStart(save,character,q,level))return false;save.setQuestState(character,q.id,1);return true;}
bool QuestEngine::turnIn(SaveGame&save,std::int64_t character,const QuestDefinition&q)const{return q.supported&&save.completeQuest(character,q.id,q.rewardItem,q.rewardQuantity);}
}
