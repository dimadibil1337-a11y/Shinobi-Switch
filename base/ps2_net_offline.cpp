#include "ps2_netplay.h"
#include "ps2_lockstep.h"
#include "runtime/ps2_settings.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
class PS2Runtime;
namespace { constexpr const char* offline="Online co-op is unavailable on this Switch build"; std::atomic<bool> rejected{false}; std::mutex toastMutex; std::string pendingToast; bool envSet(const char* key){const char*s=std::getenv(key);return s&&*s;} bool denyNet(){if(!rejected.exchange(true))std::fprintf(stderr,"[net] %s\n",offline);return false;} }
namespace ps2x::net {bool startHost(const Config&){return denyNet();} bool startGuest(const Config&,const std::string&){return denyNet();} bool acceptGuestCode(const std::string&){return denyNet();} void stop(){rejected.store(false);} Role role(){return Role::None;} State state(){return rejected.load()?State::Failed:State::Idle;} std::string lastError(){return rejected.load()?offline:"";} std::string peerName(){return {};} std::string localCode(){return {};} Stats stats(){return {};} const char* stateName(State s){switch(s){case State::Idle:return "idle";case State::Gathering:return "finding your address";case State::WaitingCode:return "waiting for the other code";case State::Connecting:return "connecting";case State::Connected:return "connected";case State::Failed:return "failed";case State::Closed:return "closed";}return "?";} void sendPad(const PadState&){} bool latestPad(PadState&){return false;} void setPacketHandler(PacketHandler){} bool sendPacket(uint8_t,const void*,size_t){return false;} }
std::atomic<int64_t> g_ps2xLockstepShiftNs{0}; bool ps2xLockstepActive(){return false;} int ps2xLockstepLocalPort(){return -1;} uint8_t ps2xLockstepLocalFlags(uint64_t){return 0;} bool ps2xLockstepTurnsWanted(){return false;} int ps2xLockstepSplitLevel(){return 0;} void ps2xLockstepNoteSplitMode(int){} void ps2xLockstepSample(uint64_t,const LsInput&){} void ps2xLockstepGet(int,uint64_t,LsInput&out){out=LsInput{};} void ps2xLockstepVblank(uint64_t,uint64_t){} bool ps2xLockstepPeerGone(){return false;} bool ps2xLockstepStats(LsStats&out){out=LsStats{};return false;} bool ps2xLockstepPreBoot(const std::filesystem::path&){if(envSet("PS2X_LOCKSTEP")||envSet("PS2X_NET_HOST")||envSet("PS2X_NET_GUEST"))return denyNet();return true;} bool ps2xLockstepRefuseSetting(const char*,const char*){return false;} void ps2xLockstepKeepOwnSetting(const char*,const char*,const std::string&){} void ps2xLockstepService(PS2Runtime&){}
bool ps2xNetOnlineView(){return false;} bool ps2xNetWholeViews(){return false;} bool ps2xNetHosting(){return false;} void ps2xNetKeepRoomForRestart(){} void ps2xNetShutdown(){ps2x::net::stop();} void ps2xNetSetClipboard(const std::string&){} void ps2xNetToast(const std::string&text){std::lock_guard<std::mutex> guard(toastMutex);pendingToast=text;} void ps2xNetToastText(const std::string&text){ps2xNetToast(text);} std::string ps2xNetTakeToast(){std::lock_guard<std::mutex> guard(toastMutex);std::string out;out.swap(pendingToast);return out;} std::string ps2xNetRoomCode(bool*joined){if(joined)*joined=false;return {};} bool ps2xNetSessionInfo(NetSessionInfo&out){out={};return false;} std::string ps2xNetTitleTag(){return {};} void ps2xNetFrame(){static bool warned=false;if(!warned&&ps2x::settings::get("online","mode")=="host"){warned=true;denyNet();ps2xNetToast(offline);}} bool ps2xNetPad(int,uint8_t*){return false;} void ps2xNetVideoResend(const uint8_t*,size_t){} void ps2xNetVideoKeyFrame(){} void ps2xNetVideoSwapPicture(std::vector<uint8_t>&,uint32_t,uint32_t,uint32_t){} void ps2xNetVideoFrame(const uint8_t*,uint32_t,uint32_t){} void ps2xNetAudio(const int16_t*,unsigned int){}
namespace ps2x::net {
    std::string base64Encode(const std::string &bytes)
    {
        static const char *k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        out.reserve((bytes.size() + 2) / 3 * 4);
        size_t i = 0;
        for (; i + 2 < bytes.size(); i += 3)
        {
            const uint32_t v = (uint8_t(bytes[i]) << 16) | (uint8_t(bytes[i + 1]) << 8) | uint8_t(bytes[i + 2]);
            out += k[(v >> 18) & 63];
            out += k[(v >> 12) & 63];
            out += k[(v >> 6) & 63];
            out += k[v & 63];
        }
        if (i + 1 == bytes.size())
        {
            const uint32_t v = uint8_t(bytes[i]) << 16;
            out += k[(v >> 18) & 63];
            out += k[(v >> 12) & 63];
            out += "==";
        }
        else if (i + 2 == bytes.size())
        {
            const uint32_t v = (uint8_t(bytes[i]) << 16) | (uint8_t(bytes[i + 1]) << 8);
            out += k[(v >> 18) & 63];
            out += k[(v >> 12) & 63];
            out += k[(v >> 6) & 63];
            out += '=';
        }
        return out;
    }

    std::string base64Decode(const std::string &text)
    {
        auto value = [](char c) -> int {
            if (c >= 'A' && c <= 'Z') return c - 'A';
            if (c >= 'a' && c <= 'z') return c - 'a' + 26;
            if (c >= '0' && c <= '9') return c - '0' + 52;
            if (c == '+' || c == '-') return 62;
            if (c == '/' || c == '_') return 63;
            return -1;
        };
        std::string out;
        uint32_t buffer = 0;
        int bits = 0;
        for (char c : text)
        {
            const int v = value(c);
            if (v < 0)
                continue; // padding, spaces, line breaks
            buffer = (buffer << 6) | static_cast<uint32_t>(v);
            bits += 6;
            if (bits >= 8)
            {
                bits -= 8;
                out += static_cast<char>((buffer >> bits) & 0xFFu);
            }
        }
        return out;
    }
}
