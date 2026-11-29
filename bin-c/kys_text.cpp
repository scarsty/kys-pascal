#include "kys_view.h"
#include "kys_content.h"
#include "kys_text.h"
#include "PotConv.h"
#include "filefunc.h"
#include <cstring>

namespace kysppc
{

std::string cp950toutf8(const char* str, int len)
{
    if (!str)
    {
        return "";
    }
    int slen = (len < 0) ? (int)strlen(str) : len;
    if (len >= 0)
    {
        const char* end = static_cast<const char*>(memchr(str, '\0', slen));
        if (end)
        {
            slen = static_cast<int>(end - str);
        }
    }
    if (slen == 0)
    {
        return "";
    }
    return PotConv::cp950toutf8(std::string(str, slen));
}

std::string utf8tocp950(const std::string& str)
{
    if (str.empty())
    {
        return "";
    }
    return PotConv::conv(str, "utf-8", "cp950");
}

std::string ChineseConversion::toTraditional(const GameView& game, const std::string& str)
{
    if (!sccS2TLoaded)
    {
        sccS2T.init({ checkFileName(game, "cc/STCharacters.txt"), checkFileName(game, "cc/STPhrases.txt") });
        sccS2TLoaded = true;
    }
    return sccS2T.conv(str);
}

std::string ChineseConversion::toSimplified(const GameView& game, const std::string& str)
{
    if (!sccT2SLoaded)
    {
        sccT2S.init({ checkFileName(game, "cc/TSCharacters.txt"), checkFileName(game, "cc/TSPhrases.txt") });
        sccT2SLoaded = true;
    }
    return sccT2S.conv(str);
}

std::string checkFileName(const GameView& game, const std::string& f)
{
    std::string result = game.content.appPath + f;
    if (!filefunc::fileExist(result))
    {
        result = game.content.appPathCommon + f;
    }
    return result;
}

int utf8follow(char c1)
{
    uint8_t c = (uint8_t)c1;
    if (c < 0x80)
    {
        return 1;
    }
    if (c < 0xC0)
    {
        return 1;
    }
    if (c < 0xE0)
    {
        return 2;
    }
    if (c < 0xF0)
    {
        return 3;
    }
    return 4;
}

} // namespace kysppc
