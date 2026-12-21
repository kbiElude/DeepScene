/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "preview_view_names.h"
#include "common/macros.h"

/* In the order of the list. */
const Stereo::Replay::Player::PreviewViewNames::Row Stereo::Replay::Player::PreviewViewNames::ROW_ARRAY[] =
{
    {"side-by-side",  "Side by side",     L"Preview: left | right",                                    PreviewView::SIDE_BY_SIDE},
    {"anaglyph-gray", "Anaglyph, grey",   L"Preview: grey anaglyph, red = left eye, cyan = right eye", PreviewView::ANAGLYPH_GRAY},
    {"anaglyph",      "Anaglyph, colour", L"Preview: colour anaglyph, for red-cyan glasses",           PreviewView::ANAGLYPH_COLOR},
    {"difference",    "Difference",       L"Preview: difference of the eyes",                          PreviewView::ABSOLUTE_DIFFERENCE},
    {"blend",         "Blend",            L"Preview: blend of the eyes",                               PreviewView::BLEND},
    {"blink",         "Blink",            L"Preview: left and right in turn",                          PreviewView::BLINK}
};

const char* Stereo::Replay::Player::PreviewViewNames::get_command_line_name_ptr(const PreviewView& in_view)
{
    return get_row(in_view).command_line_name_ptr;
}

const char* Stereo::Replay::Player::PreviewViewNames::get_label_ptr(const PreviewView& in_view)
{
    return get_row(in_view).label_ptr;
}

const wchar_t* Stereo::Replay::Player::PreviewViewNames::get_title_ptr(const PreviewView& in_view)
{
    return get_row(in_view).title_ptr;
}

std::vector<Stereo::Replay::Player::PreviewView> Stereo::Replay::Player::PreviewViewNames::get_view_vec()
{
    std::vector<PreviewView> result_vec;

    for (const auto& row : ROW_ARRAY)
    {
        result_vec.push_back(row.view);
    }

    return result_vec;
}

bool Stereo::Replay::Player::PreviewViewNames::parse_command_line_name(const std::string& in_name,
                                                                       PreviewView*       out_view_ptr)
{
    bool result = false;

    for (const auto& row : ROW_ARRAY)
    {
        if (in_name == row.command_line_name_ptr)
        {
            *out_view_ptr = row.view;
            result        = true;
        }
    }

    return result;
}

const Stereo::Replay::Player::PreviewViewNames::Row& Stereo::Replay::Player::PreviewViewNames::get_row(const PreviewView& in_view)
{
    const Row* result_ptr = nullptr;

    for (const auto& row : ROW_ARRAY)
    {
        if (row.view == in_view)
        {
            result_ptr = &row;
        }
    }

    if (result_ptr == nullptr)
    {
        AI_FAIL_UNSUPPORTED(in_view);
    }

    return *result_ptr;
}
