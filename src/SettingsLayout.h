#pragma once
#include "Controls.h"

namespace settings::mcm {
// One plan per visit to a page. Recycled cells and focus changes never
// change its geometry. Header banners alone keep the original layout.
inline bool WantsSplit(const Mod& mod,const std::wstring& scope) {
    if (mod.framework || mod.readOnly || mod.layout==PageLayout::List) return false;
    if (mod.layout==PageLayout::Split || mod.thumbnail) return true;
    for (const auto& f:mod.fields) if (!f.unavailable && f.page==scope &&
        (!f.preview.empty() || !f.previewTexture.empty())) return true;
    return false;
}

struct PictureFit {
    float x{},y{},width{},height{};
    static PictureFit Fit(int w,int h,float width,float height) {
        if (w<=0 || h<=0 || w>16384 || h>16384 || width<=0 || height<=0) return {};
        const float scale=width/w < height/h ? width/w : height/h;
        return {(width-w*scale)/2,(height-h*scale)/2,w*scale,h*scale};
    }
};
}
