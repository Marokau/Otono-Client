#include "DropRenderer.hpp"
#include <algorithm>
#include <cmath>
namespace archive {
DropRenderer::DropRenderer(const std::filesystem::path& file){if(std::filesystem::exists(file))archive_=std::make_unique<wz::WzArchive>(file,95);}
const DropRenderer::Icon* DropRenderer::icon(std::int32_t item)const{
    if(const auto found=icons_.find(item);found!=icons_.end())return found->second?&*found->second:nullptr;
    auto& result=icons_[item]; if(!archive_||item<=0)return nullptr;
    auto id=std::to_string(item);id.insert(0,8-id.size(),'0');
    const auto category=item/1'000'000;
    const char* folder=category==2?"Consume":category==3?"Install":category==4?"Etc":category==5?"Cash":nullptr;
    if(!folder)return nullptr; const auto imagePath=std::string(folder)+"/"+id.substr(0,4)+".img";
    if(!archive_->root().image(imagePath))return nullptr; const auto image=archive_->loadImage(imagePath);
    const auto nodePath=id+"/info/icon";const auto*node=image.find(nodePath);const auto*canvas=node?std::get_if<wz::Canvas>(&node->value):nullptr;
    if(!canvas)return nullptr;Vector2 origin{};if(const auto*value=node->child("origin"))if(const auto*point=std::get_if<wz::Vector2D>(&value->value))origin={static_cast<float>(point->x),static_cast<float>(point->y)};
    result=Icon{cache_.load(imagePath+"/"+nodePath,*canvas),origin};return &*result;
}
bool DropRenderer::draw(const std::vector<DropSnapshot>& drops)const{bool any=false;for(const auto&drop:drops)if(const auto*visible=icon(drop.itemId)){const auto t=std::clamp(drop.age/0.6,0.0,1.0);const auto arc=4*t*(1-t)*28;DrawTextureV(*visible->texture,{static_cast<float>(drop.position.x)-visible->origin.x,static_cast<float>(drop.position.y-arc)-visible->origin.y},WHITE);any=true;}return any;}
}
