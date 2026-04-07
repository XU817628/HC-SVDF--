#include "hcsvdf/SseHub.h"
#include "Logger.h"

namespace hcsvdf
{
    void SseHub::Add(const std::string &device_id, CSocketBase *client)
    {
        if (!client)
            return;
        std::lock_guard<std::mutex> lk(m_mu);
        m_subs[device_id][(int)(*client)] = client;
    }

    void SseHub::Remove(int fd)
    {
        std::lock_guard<std::mutex> lk(m_mu);
        for (auto it = m_subs.begin(); it != m_subs.end();)
        {
            it->second.erase(fd);
            if (it->second.empty())
                it = m_subs.erase(it);
            else
                ++it;
        }
    }

    void SseHub::Publish(const std::string &device_id, const std::string &event_name, const std::string &json_payload)
    {
        std::vector<CSocketBase *> targets;
        {
            std::lock_guard<std::mutex> lk(m_mu);
            auto it = m_subs.find(device_id);
            if (it == m_subs.end())
                return;
            for (auto &kv : it->second)
            {
                targets.push_back(kv.second);
            }
        }

        std::string evt = MakeEvent(event_name, json_payload);
        Buffer buf(evt.c_str());
        for (CSocketBase *c : targets)
        {
            if (!c)
                continue;
            int ret = c->Send(buf);
            if (ret != 0)
            {
                TRACEW("sse send failed fd=%d ret=%d", (int)(*c), ret);
            }
        }
    }

    std::string SseHub::MakeEvent(const std::string &event_name, const std::string &json_payload)
    {
        std::string out;
        out.reserve(event_name.size() + json_payload.size() + 32);
        out += "event: ";
        out += event_name;
        out += "\n";
        out += "data: ";
        out += json_payload;
        out += "\n\n";
        return out;
    }
}

