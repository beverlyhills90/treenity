export module subscriber;

import std;

export namespace sub{
    class Subscriber{
    public:
        std::string name;
        std::string prefix;
        std::uint32_t offset;
    };
}