export module channel;

import std;

export namespace chan{
     template<typename T>
     class Channel{
         private:
             std::mutex mx;
             std::condition_variable cv;
             std::queue<T> buf;
             bool is_open = true;
         public:
             auto close() -> void{
                 {
                     std::lock_guard<std::mutex> guard(mx);
                     is_open = false;
                 }
                 cv.notify_all();
             }
             
             auto send(T moved) -> bool{
                 std::lock_guard guard(mx);
                 if (!is_open)
                     return false;
                 buf.push(std::move(moved));
                 cv.notify_one();
                 return true;
             }
             
             auto receive() -> std::optional<T>{
                 std::unique_lock guard(mx);
                 cv.wait(guard, [&](){
                    return !buf.empty() || !is_open;
                });
                if (buf.empty() && !is_open)
                    return std::nullopt;
                auto obj = std::move(buf.front());
                buf.pop();
                return obj;
             }
             
            auto is_close() -> bool{
                std::lock_guard guard(mx);
                return !is_open;
            }
     };
}
