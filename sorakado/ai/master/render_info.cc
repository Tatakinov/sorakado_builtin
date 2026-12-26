#include "sorakado/ai/master/render_info.h"

#include <cassert>

#include <SDL3_ttf/SDL_ttf.h>

#include "logger.h"
#include "sorakado/ai/master/character.h"
#include "sorakado/util.h"

namespace sorakado::ai::master {
    namespace {
        constexpr int kLineSpace = 1;
    }

    RenderInfo::RenderInfo(Character &parent, int side, ImageCache &image_cache, FontCache &font_cache) : sorakado::RenderInfo(image_cache), parent_(&parent), side_(side), balloon_id_(-1), direction_(false), scroll_(0), shown_(false), scale_(100), is_vertical_(false), origin_x_(0), origin_y_(0), font_cache_(font_cache) {
        clear(true);
    }

    RenderInfo::~RenderInfo() {}

    void RenderInfo::reconfigure() {
        post::Post prev = post_;
        clear(true);
        // truly clear
        post_.data.clear();
        for (const auto &data : prev.data) {
            if (data.head.valid) {
                newBuffer(true);
                post_.data.back().head = data.head;
                calculatePosition();
            }
            else if (data.head.link_begin || data.head.link_end) {
                newBuffer(false);
                post_.data.back().head = data.head;
                calculatePosition();
            }
            else {
                bool continue_flag = (post_.data.back().content.type == post::ContentType::Text && data.content.type == post::ContentType::Text && post_.data.back().content.attr == data.content.attr);
                if (!continue_flag) {
                    newBuffer(false);
                    calculatePosition();
                }
            }
            post_.data.back().content.attr = data.content.attr;
            switch (data.content.type) {
                case post::ContentType::Text:
                    for (auto s : util::UTF8Split(data.content.data)) {
                        appendText(s);
                    }
                    break;
                default:
                    // TODO stub
                    break;
            }
        }
    }

    void RenderInfo::calculatePosition() {
        if (post_.data.size() == 0) {
            return;
        }
        auto &last = post_.data.back();
        if (post_.data.size() == 1) {
            last.head.x.value = origin_x_;
            last.position.x = origin_x_;
        }
        else if (last.head.x.type == post::PointType::Absolute) {
            last.position.x = origin_x_ + last.head.x.value;
        }
        else {
            if (is_vertical_) {
                auto &pos = post_.data[post_.data.size() - 2].position;
                last.position.x = pos.x + last.head.x.value;
            }
            else {
                auto &pos = post_.data[post_.data.size() - 2].position;
                last.position.x = pos.x + pos.w + last.head.x.value;
            }
        }
        if (post_.data.size() == 1) {
            last.head.y.value = origin_y_;
            last.position.y = origin_y_;
        }
        else if (last.head.y.type == post::PointType::Absolute) {
            last.position.y = origin_y_ + last.head.y.value;
        }
        else {
            if (is_vertical_) {
                auto &pos = post_.data[post_.data.size() - 2].position;
                last.position.y = pos.y + pos.h + last.head.y.value;
            }
            else {
                auto &pos = post_.data[post_.data.size() - 2].position;
                last.position.y = pos.y + last.head.y.value;
            }
        }
    }

    void RenderInfo::clear(bool initialize) {
        if (initialize) {
            post_.data.clear();
            newBuffer(true);
        }
        else {
            newBuffer(true);
            setCursorPosition("x", 0, true, MoveUnit::Px);
            setCursorPosition("y", 0, true, MoveUnit::Px);
            auto last = post_.data.back();
            post_.data.clear();
            post_.data.push_back(last);
        }
        link_ = {
            .hit_region_list = {},
            .content = {
                .is_anchor = false,
                .text = "",
                .event = "",
                .args = {},
            },
        };
    }

    void RenderInfo::setVertical(bool enable) {
        is_vertical_ = enable;
    }

    void RenderInfo::setScale(int scale) {
        if (scale == scale_) {
            return;
        }
        scale_ = scale;
        change();
    }

    void RenderInfo::setOrigin(int x, int y) {
        if (origin_x_ == x && origin_y_ == y) {
            return;
        }
        origin_x_ = x;
        origin_y_ = y;
    }

    void RenderInfo::setValidRect(int x, int y, int w, int h) {
        if (valid_rect_.x == x && valid_rect_.y == y && valid_rect_.w == w && valid_rect_.h == h) {
            return;
        }
        valid_rect_ = {x, y, w, h};
    }

    void RenderInfo::setWrapPoint(int p) {
        if (wrap_point_ == p) {
            return;
        }
        wrap_point_ = p;
    }

    void RenderInfo::newBuffer(bool new_line) {
        change();
        if (post_.data.size() == 0) {
            post_.data.push_back({
                .position = {origin_x_, origin_y_, 0, 0},
                .content = {
                    .type = post::ContentType::Undefined,
                    .data = "",
                    .attr = post::Attribute{
                        .font = "default",
                        .height = std::nullopt,
                        .color = "default",
                        .bold = "default",
                        .italic = "default",
                        .strike = "default",
                        .underline = "default",
                        .sup = "default",
                        .sub = "default",
                        .as_char = false,
                        .opaque = false,
                        .use_self_alpha = false,
                        .fixed = false,
                        .foreground = false,
                        .is_sstp_marker = false,
                        .clipping = std::nullopt,
                    }
                },
                .head = {
                    .valid = new_line,
                    .x = {
                        .type = post::PointType::Absolute,
                        .value = origin_x_
                    },
                    .y = {
                        .type = post::PointType::Absolute,
                        .value = origin_y_
                    }
                }
            });
        }
        else {
            post::Data last = {
                .position = {origin_x_, origin_y_, 0, 0},
                .content = {
                    .type = post::ContentType::Undefined,
                    .data = "",
                    .attr = post::Attribute{
                        .font = "default",
                        .height = std::nullopt,
                        .color = "default",
                        .bold = "default",
                        .italic = "default",
                        .strike = "default",
                        .underline = "default",
                        .sup = "default",
                        .sub = "default",
                        .as_char = false,
                        .opaque = false,
                        .use_self_alpha = false,
                        .fixed = false,
                        .foreground = false,
                        .is_sstp_marker = false,
                        .clipping = std::nullopt,
                    }
                },
                .head = {
                    .valid = new_line,
                    .x = {
                        .type = post::PointType::Absolute,
                        .value = origin_x_
                    },
                    .y = {
                        .type = post::PointType::Absolute,
                        .value = origin_y_
                    }
                }
            };
            for (auto it = post_.data.rbegin(); it != post_.data.rend(); it++) {
                if (it->head.valid || it->content.type == post::ContentType::Text || (it->content.type == post::ContentType::Image && it->content.attr.as_char)) {
                    last = *it;
                    break;
                }
            }
            if (is_vertical_) {
                post_.data.push_back({
                    .position = {last.position.x, last.position.y + last.position.h, 0, 0},
                    .content = {
                        .type = post::ContentType::Undefined,
                        .data = "",
                        .attr = last.content.attr // FIXME init image option
                    },
                    .head = {
                        .valid = new_line,
                        .x = {
                            .type = post::PointType::Relative,
                            .value = 0
                        },
                        .y = {
                            .type = post::PointType::Relative,
                            .value = 0
                        },
                    }
                });
            }
            else {
                post_.data.push_back({
                    .position = {last.position.x + last.position.w, last.position.y, 0, 0},
                    .content = {
                        .type = post::ContentType::Undefined,
                        .data = "",
                        .attr = last.content.attr // FIXME init image option
                    },
                    .head = {
                        .valid = new_line,
                        .x = {
                            .type = post::PointType::Relative,
                            .value = 0
                        },
                        .y = {
                            .type = post::PointType::Relative,
                            .value = 0
                        },
                    }
                });
            }
        }
    }

    Region RenderInfo::getRegion() const {
        if (balloon_id_ == -1 || !shown_) {
            return {};
        }
        auto filename = util::balloonSide2str(side_, balloon_id_, direction_);
        auto info = image_cache_.get(filename);
        if (!info) {
            LOG("not found: ", filename);
            return {};
        }
        return info->region();
    }

    std::unique_ptr<WrapSurface> RenderInfo::getSurface() const {
        if (balloon_id_ == -1 || !shown_) {
            std::unique_ptr<WrapSurface> invalid;
            return invalid;
        }
        auto filename = util::balloonSide2str(side_, balloon_id_, direction_);
        auto info = image_cache_.get(filename);
        if (!info) {
            LOG("not found: ", filename);
            std::unique_ptr<WrapSurface> invalid;
            return invalid;
        }
        WrapSurface balloon(*info);
        auto dst = std::make_unique<WrapSurface>(balloon.width(), balloon.height());
        SDL_ClearSurface(dst->surface(), 0, 0, 0, 0);
        SDL_SetSurfaceBlendMode(balloon.surface(), SDL_BLENDMODE_BLEND);
        SDL_BlitSurface(balloon.surface(), nullptr, dst->surface(), nullptr);

        for (const auto &data : post_.data) {
            if (data.content.type != post::ContentType::Image || data.content.attr.foreground) {
                continue;
            }
            if (outOfValidRect(data.position)) {
                continue;
            }
            std::u8string u8p(data.content.data.begin(), data.content.data.end());
            std::filesystem::path path = u8p;
            auto info = image_cache_.get(path, std::nullopt, data.content.attr.use_self_alpha);
            if (!info) {
                continue;
            }
            auto s = std::make_unique<WrapSurface>(*info);
            SDL_Rect src_r = generateSrcRect(data.position);
            SDL_Rect dst_r = generateDstRect(data.position, src_r);
            SDL_BlitSurface(s->surface(), &src_r, dst->surface(), &dst_r);
        }
        for (const auto &data : post_.data) {
            if (data.content.type != post::ContentType::Text) {
                continue;
            }
            if (data.content.data.length() == 0) {
                continue;
            }
            if (outOfValidRect(data.position)) {
                continue;
            }
            auto *font = (font_cache_.get(data.content.attr.font)->font() != nullptr) ? font_cache_.get(data.content.attr.font) : font_cache_.get("default");
            FontResizer resizer(font->font(), scale_);
            // HACK:
            // 本来はTopToBottomを指定すべきだが、
            // 現状(SDL3-ttf v3.2.2)文字の順序が逆に表示されるので
            // BottomToTopを指定する。
            FontVerticalizer verticalizer(font->font(), (is_vertical_ ? TTF_DIRECTION_BTT : TTF_DIRECTION_LTR));
            auto &color = data.content.attr.color;
            sorakado::Color c = {0, 0, 0, 0};
            if (std::holds_alternative<sorakado::Color>(color)) {
                c = std::get<sorakado::Color>(color);
            }
            else {
                auto s = std::get<std::string>(color);
                int id = util::balloon2id(balloon_id_, direction_);
                if (s == "default") {
                    c = parent_->getDefaultColor(id);
                }
                else if (s == "disable") {
                    c = parent_->getDisableColor(id);
                }
            }
            SDL_Surface *text = TTF_RenderText_Blended(font->font(), data.content.data.data(), data.content.data.length(), {c.r, c.g, c.b, c.a});
            SDL_Rect src_r = generateSrcRect(data.position);
            SDL_Rect dst_r = generateDstRect(data.position, src_r);
            SDL_BlitSurface(text, &src_r, dst->surface(), &dst_r);
            SDL_DestroySurface(text);
        }
        for (const auto &data : post_.data) {
            if (data.content.type != post::ContentType::Image || !data.content.attr.foreground) {
                continue;
            }
            if (outOfValidRect(data.position)) {
                continue;
            }
            std::u8string u8p(data.content.data.begin(), data.content.data.end());
            std::filesystem::path path = u8p;
            auto info = image_cache_.get(path, std::nullopt, data.content.attr.use_self_alpha);
            if (!info) {
                continue;
            }
            auto s = std::make_unique<WrapSurface>(*info);
            SDL_Rect src_r = generateSrcRect(data.position);
            SDL_Rect dst_r = generateDstRect(data.position, src_r);
            SDL_BlitSurface(s->surface(), &src_r, dst->surface(), &dst_r);
        }
        return dst;
    }

    std::unique_ptr<WrapTexture> RenderInfo::getTexture(renderer_t *renderer, TextureCache &texture_cache) const {
        auto s = getSurface();
        if (!s) {
            std::unique_ptr<WrapTexture> invalid;
            return invalid;
        }
        auto t = std::make_unique<WrapTexture>(renderer, s->surface(), true);
        auto list = getHitRegion();
        if (list.size() == 0) {
            return t;
        }
        auto flip = std::make_unique<WrapTexture>(renderer, 1, 1, true);
        SDL_SetRenderTarget(renderer, flip->texture());
        SDL_SetRenderDrawColor(renderer, 0x7f, 0x7f, 0x7f, 0x7f);
        SDL_RenderClear(renderer);
        auto dst = std::make_unique<WrapTexture>(renderer, t->width(), t->height(), true);
        SDL_SetRenderTarget(renderer, dst->texture());
        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 0x00);
        SDL_RenderClear(renderer);
        SDL_RenderTexture(renderer, t->texture(), nullptr, nullptr);
        SDL_BlendMode old;
        SDL_GetRenderDrawBlendMode(renderer, &old);
        SDL_BlendMode m = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE_MINUS_DST_COLOR, SDL_BLENDFACTOR_ZERO, SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        SDL_SetRenderDrawBlendMode(renderer, m);
        for (auto &rect : list) {
            SDL_FRect r = {rect.x, rect.y, rect.w, rect.h};
            SDL_RenderTexture(renderer, flip->texture(), nullptr, &r);
        }
        SDL_SetRenderDrawBlendMode(renderer, old);

        SDL_SetRenderTarget(renderer, nullptr);
        return dst;
    }

    void RenderInfo::setID(int id) {
        int tmp_id = (id / 2) * 2;
        auto filename = util::balloonSide2str(side_, tmp_id, direction_);
        auto info = image_cache_.get(filename);
        if (!info) {
            LOG("balloon.set:", filename, "not found");
            return;
        }
        balloon_id_ = tmp_id;
        id = util::balloon2id(balloon_id_, direction_);
        int x = 0, y = 0, w = 0, h = 0;

        int value_x = 0, value_y = 0;
        auto value = parent_->getInfo(id, "validrect.left", "0");
        util::to_x(value, x);
        if (x < 0) {
            x += info->width();
        }
        if (!is_vertical_) {
            value_x = x;
        }
        value = parent_->getInfo(id, "validrect.top", "0");
        util::to_x(value, y);
        if (y < 0) {
            y += info->height();
        }
        value_y = y;
        value = parent_->getInfo(id, "validrect.right", "0");
        util::to_x(value, w);
        if (w <= 0) {
            w += info->width();
        }
        w -= x;
        if (is_vertical_) {
            value_x = x + w;
        }
        value = parent_->getInfo(id, "validrect.bottom", "0");
        util::to_x(value, h);
        if (h <= 0) {
            h += info->height();
        }
        h -= y;
        setValidRect(x, y, w, h);

        value = parent_->getInfo(id, "origin.x", std::to_string(value_x));
        util::to_x(value, x);
        if (x < 0) {
            x += info->width();
        }
        value = parent_->getInfo(id, "origin.y", std::to_string(value_y));
        util::to_x(value, y);
        if (y < 0) {
            y += info->height();
        }
        setOrigin(x, y);

        if (is_vertical_) {
            value = parent_->getInfo(id, "wordwrappoint.y", "0");
            util::to_x(value, y);
            if (y <= 0) {
                y += info->height();
            }
            setWrapPoint(y);
        }
        else {
            value = parent_->getInfo(id, "wordwrappoint.x", "0");
            util::to_x(value, x);
            if (x <= 0) {
                x += info->width();
            }
            setWrapPoint(x);
        }
        reconfigure();
        change();
    }

    void RenderInfo::setDirection(bool direction) {
        if (direction_ != direction) {
            direction_ = direction;
            setID(balloon_id_);
            change();
        }
    }

    void RenderInfo::scroll(int diff) {
        auto filename = util::balloonSide2str(side_, balloon_id_, direction_);
        auto info = image_cache_.get(filename);
        if (!info) {
            return;
        }
        if (is_vertical_) {
            int w_min = 0;
            for (auto &data : post_.data) {
                w_min = std::min(w_min, data.position.x - data.position.w);
            }
            auto *font = font_cache_.get("default");
            scroll_ -= diff * (TTF_GetFontHeight(font->font()) + kLineSpace);
            scroll_ = std::min(scroll_, -w_min);
            scroll_ = std::max(scroll_, 0);
        }
        else {
            int h_max = 0;
            for (auto &data : post_.data) {
                h_max = std::max(h_max, data.position.y + data.position.h);
            }
            auto *font = font_cache_.get("default");
            scroll_ -= diff * (TTF_GetFontHeight(font->font()) + kLineSpace);
            scroll_ = std::min(scroll_, h_max - valid_rect_.y - valid_rect_.h);
            scroll_ = std::max(scroll_, 0);
        }
        change();
    }

    void RenderInfo::hit(int x, int y) {
        std::vector<Rect> list;
        LinkContent content;
        bool hit = false;
        bool in_link = false;
        x = x * 100.0 / scale_;
        y = y * 100.0 / scale_;
        for (auto &data : post_.data) {
            if (data.head.link_begin) {
                auto begin = data.head.link_begin.value();
                content.is_anchor = begin.is_anchor;
                content.event = begin.event;
                content.args = begin.args;
                in_link = true;
            }
            if (in_link) {
                auto &p = data.position;
                Rect r = {
                    p.x * scale_ / 100.0,
                    p.y * scale_ / 100.0,
                    p.w * scale_ / 100.0,
                    p.h * scale_ / 100.0,
                };
                list.push_back(r);
                if (data.content.type == post::ContentType::Text) {
                    content.text += data.content.data;
                }
                hit = hit || (x >= p.x && x < p.x + p.w && y >= (p.y - scroll_) && y < (p.y - scroll_) + p.h);
            }
            if (data.head.link_end) {
                in_link = false;
                if (hit) {
                    break;
                }
                list.clear();
                content = {
                    .is_anchor = false,
                    .text = "",
                    .event = "",
                    .args = {},
                };
            }
        }
        if (list != link_.hit_region_list) {
            LOG("hit!");
            link_.hit_region_list = list;
            link_.content = content;
            change();
        }
    }

    std::vector<Rect> RenderInfo::getHitRegion() const {
        auto ret = link_.hit_region_list;
        for (auto &r : ret) {
            r.y -= scroll_ * scale_ / 100.0;
        }
        return ret;
    }

    void RenderInfo::appendText(const std::string &text) {
        if (text.empty()) {
            return;
        }
        if (balloon_id_ == -1) {
            setID(0);
        }
        change();
        auto &last = post_.data.back();
        auto *font = font_cache_.get(last.content.attr.font) ? font_cache_.get(last.content.attr.font) : font_cache_.get("default");
        FontVerticalizer verticalizer(font->font(), (is_vertical_ ? TTF_DIRECTION_BTT : TTF_DIRECTION_LTR));
        std::string tmp;
        int size;
        switch (last.content.type) {
            case post::ContentType::Image:
                newBuffer(false);
            case post::ContentType::Undefined:
                post_.data.back().content.type = post::ContentType::Text;
                post_.data.back().content.data = text;
                calculatePosition();
                if (is_vertical_) {
                    // HACK:
                    // 縦書きではTTF_MeasureStringが
                    // 期待通りの動作をしないため、
                    // 渋々SDL_Surfaceを作ってその大きさを使う
                    SDL_Surface *s = TTF_RenderText_Blended(font->font(), text.data(), text.length(), {0xff, 0xff, 0xff, 0xff});
                    if (s != nullptr) {
                        post_.data.back().position.w = s->w;
                        post_.data.back().position.h = s->h;
                        SDL_DestroySurface(s);
                    }
                }
                else {
                    TTF_MeasureString(font->font(), text.data(), text.length(), 0, &size, nullptr);
                    post_.data.back().position.w = size;
                    post_.data.back().position.h = TTF_GetFontHeight(font->font());
                }
                break;
            case post::ContentType::Text:
                tmp = last.content.data + text;
                if (is_vertical_) {
                    SDL_Surface *concat = TTF_RenderText_Blended(font->font(), tmp.data(), tmp.length(), {0xff, 0xff, 0xff, 0xff});
                    if (concat != nullptr) {
                        if (concat->h < wrap_point_ - origin_y_) {
                            last.content.data = tmp;
                            last.position.w = concat->w;
                            last.position.h = concat->h;
                        }
                        else {
                            newBuffer(false);
                            newLine("");
                            SDL_Surface *s = TTF_RenderText_Blended(font->font(), text.data(), text.length(), {0xff, 0xff, 0xff, 0xff});
                            post_.data.back().content.type = post::ContentType::Text;
                            post_.data.back().content.data = text;
                            post_.data.back().position.w = s->w;
                            post_.data.back().position.h = s->h;
                            SDL_DestroySurface(s);
                        }
                        SDL_DestroySurface(concat);
                    }
                }
                else {
                    TTF_MeasureString(font->font(), tmp.data(), tmp.length(), 0, &size, nullptr);
                    if (size < wrap_point_ - origin_x_) {
                        last.content.data = tmp;
                        last.position.w = size;
                    }
                    else {
                        newBuffer(false);
                        newLine("");
                        post_.data.back().content.type = post::ContentType::Text;
                        post_.data.back().content.data = text;
                        TTF_MeasureString(font->font(), text.data(), text.length(), 0, &size, nullptr);
                        post_.data.back().position.w = size;
                        post_.data.back().position.h = TTF_GetFontHeight(font->font());
                    }
                }
                break;
            default:
                break;
        }
        // scroll
        auto filename = util::balloonSide2str(side_, balloon_id_, direction_);
        auto info = image_cache_.get(filename);
        if (!info) {
            LOG("not found: ", filename);
            return;
        }
        if (is_vertical_) {
            int w_min = 0;
            for (auto &data : post_.data) {
                w_min = std::min(w_min, data.position.x - data.position.w);
            }
            scroll_ = -std::min(0, w_min);
        }
        else {
            int h_max = 0;
            for (auto &data : post_.data) {
                h_max = std::max(h_max, data.position.y + data.position.h);
            }
            scroll_ = std::max(0, h_max - valid_rect_.y - valid_rect_.h);
        }
    }

    void RenderInfo::appendLinkBegin(bool is_anchor, const std::string &event, const std::vector<std::string> &args) {
        newBuffer(false);
        auto &last = post_.data.back();
        post::LinkBegin link = {
            .is_anchor = is_anchor,
            .event = event,
            .args = args,
        };
        last.head.link_begin = std::make_optional<post::LinkBegin>(link);
    }

    void RenderInfo::appendLinkEnd() {
        auto &last = post_.data.back();
        post::LinkEnd link;
        last.head.link_end = std::make_optional<post::LinkEnd>(link);
    }

    void RenderInfo::appendImage(const std::filesystem::path &path, int x, int y, bool as_char, bool opaque, bool use_self_alpha, std::optional<Rect> &clipping, bool scaling, bool fixed, bool foreground, const std::optional<std::string> &source) {
        auto info = image_cache_.get(path, std::nullopt, use_self_alpha);
        if (!info) {
            return;
        }
        if (!post_.data.empty()) {
            auto &last = post_.data.back();
            if (last.content.type != post::ContentType::Undefined) {
                newBuffer(false);
            }
        }
        auto &last = post_.data.back();
        if (!as_char) {
            if (is_vertical_) {
                // 描画時にwを引くのであらかじめ足しておく。
                last.position.x = x + info->width();
                last.position.y = y;
            }
            else {
                last.position.x = x;
                last.position.y = y;
            }
        }
        std::u8string u8p = path.u8string();
        std::string p(u8p.begin(), u8p.end());
        last.position.w = info->width();
        last.position.h = info->height();
        last.content.type = post::ContentType::Image;
        last.content.data = p;
        last.content.attr.as_char = as_char;
        last.content.attr.opaque = opaque;
        last.content.attr.use_self_alpha = use_self_alpha;
        last.content.attr.fixed = fixed;
        last.content.attr.foreground = foreground;
        last.content.attr.is_sstp_marker = false;
        last.content.attr.clipping = clipping;
    }

    void RenderInfo::setCursorPosition(const std::string &axis, double value, bool is_absolute, MoveUnit unit) {
        auto &last = post_.data.back();
        auto *font = font_cache_.get(last.content.attr.font) ? font_cache_.get(last.content.attr.font) : font_cache_.get("default");
        FontVerticalizer verticalizer(font->font(), (is_vertical_ ? TTF_DIRECTION_BTT : TTF_DIRECTION_LTR));
        int size;
        TTF_MeasureString(font->font(), "0", 1, 0, &size, nullptr);
        auto f_size = TTF_GetFontHeight(font->font());
        switch (unit) {
            case MoveUnit::Px:
                value = static_cast<int>(value);
                break;
            case MoveUnit::Em:
                if (is_vertical_) {
                    if (axis == "x") {
                        value *= f_size;
                    }
                    else if (axis == "y") {
                        value *= size;
                    }
                }
                else {
                    if (axis == "x") {
                        value *= size;
                    }
                    else if (axis == "y") {
                        value *= f_size;
                    }
                }
                break;
            case MoveUnit::Lh:
                if (is_vertical_) {
                    if (axis == "x") {
                        for (auto it = post_.data.rbegin(); it != post_.data.rend(); it++) {
                            // '\n'による改行の場合は最後にUndefinedなデータがあるので無視する
                            if (it == post_.data.rbegin() && it->content.type == post::ContentType::Undefined) {
                                continue;
                            }
                            if (it->content.type == post::ContentType::Text || (it->content.type == post::ContentType::Image && it->content.attr.as_char)) {
                                if (f_size < it->position.w) {
                                    f_size = it->position.w;
                                }
                            }
                            if (it->head.valid) {
                                break;
                            }
                        }
                        value *= f_size + kLineSpace;
                    }
                    else if (axis == "y") {
                        value *= size;
                    }
                }
                else {
                    if (axis == "x") {
                        value *= size;
                    }
                    else if (axis == "y") {
                        for (auto it = post_.data.rbegin(); it != post_.data.rend(); it++) {
                            // '\n'による改行の場合は最後にUndefinedなデータがあるので無視する
                            if (it == post_.data.rbegin() && it->content.type == post::ContentType::Undefined) {
                                continue;
                            }
                            if (it->content.type == post::ContentType::Text || (it->content.type == post::ContentType::Image && it->content.attr.as_char)) {
                                if (f_size < it->position.h) {
                                    f_size = it->position.h;
                                }
                            }
                            if (it->head.valid) {
                                break;
                            }
                        }
                        value *= f_size + kLineSpace;
                    }
                }
                break;
        }
        if (axis == "x") {
            last.head.x.value = value;
            if (is_absolute) {
                last.head.x.type = post::PointType::Absolute;
            }
            else {
                last.head.x.type = post::PointType::Relative;
            }
        }
        else if (axis == "y") {
            last.head.y.value = value;
            if (is_absolute) {
                last.head.y.type = post::PointType::Absolute;
            }
            else {
                last.head.y.type = post::PointType::Relative;
            }
        }
        calculatePosition();
    }

    void RenderInfo::newLine(const std::string &arg) {
        double x = 0, y = 1;
        if (arg == "half") {
            y = 0.5;
        }
        else if (!arg.empty()) {
            std::istringstream iss(arg);
            iss >> y;
            y /= 100;
        }
        if (is_vertical_) {
            std::swap(x, y);
            x = -x;
        }
        setCursorPosition("x", x, !is_vertical_, MoveUnit::Lh);
        setCursorPosition("y", y, is_vertical_, MoveUnit::Lh);
    }

    bool RenderInfo::outOfValidRect(const Rect &r) const {
        const auto x = valid_rect_.x;
        const auto y = valid_rect_.y;
        const auto w = valid_rect_.w;
        const auto h = valid_rect_.h;
        if (x > r.x + r.w) {
            return true;
        }
        if (y > r.y + r.h - scroll_) {
            return true;
        }
        if (x + w < r.x) {
            return true;
        }
        if (y + h < r.y - scroll_) {
            return true;
        }
        return false;
    }

    SDL_Rect RenderInfo::generateSrcRect(const Rect &rect) const {
        auto r = rect;
        SDL_Rect ret = {0, 0, r.w, r.h};
        const auto x = valid_rect_.x;
        const auto y = valid_rect_.y;
        const auto w = valid_rect_.w;
        const auto h = valid_rect_.h;
        if (is_vertical_) {
            r.x -= r.w;
            if (r.y < y) {
                ret.y = y - r.y;
            }
            if (r.x - scroll_ < x) {
                ret.x = x - (r.x - scroll_);
            }
            if (r.y + r.h > y + h) {
                ret.h = r.h + (y + h - r.y - r.h);
            }
            if (r.x + r.w - scroll_ > x + w) {
                ret.w = r.w + (x + w - (r.x + r.w - scroll_)) - ret.x;
            }
        }
        else {
            if (r.x < x) {
                ret.x = x - r.x;
            }
            if (r.y - scroll_ < y) {
                ret.y = y - (r.y - scroll_);
            }
            if (r.x + r.w > x + w) {
                ret.w = r.w + (x + w - r.x - r.w);
            }
            if (r.y + r.h - scroll_ > y + h) {
                ret.h = r.h + (y + h - (r.y + r.h - scroll_)) - ret.y;
            }
        }
        ret.x *= scale_ / 100.0;
        ret.y *= scale_ / 100.0;
        ret.w *= scale_ / 100.0;
        ret.h *= scale_ / 100.0;
        return ret;
    }

    SDL_Rect RenderInfo::generateDstRect(const Rect &rect, const SDL_Rect &src) const {
        auto r = rect;
        if (is_vertical_) {
            r.x -= r.w;
            return {(r.x - scroll_ + src.x) * scale_ / 100, (r.y + src.y) * scale_ / 100, src.w * scale_ / 100, src.h * scale_ / 100};
        }
        else {
            return {(r.x + src.x) * scale_ / 100, (r.y - scroll_ + src.y) * scale_ / 100, src.w * scale_ / 100, src.h * scale_ / 100};
        }
    }
}
