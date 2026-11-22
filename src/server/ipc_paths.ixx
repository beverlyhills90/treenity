export module ipc_paths;
import std;

export class IpcPaths{
    private:
        std::vector<std::string> regist;
        mutable std::shared_mutex mx;

    public:
        IpcPaths() = default;
        auto add(const std::string& path) -> void{
            std::unique_lock lock(mx);
            if (std::find(regist.begin(), regist.end(), path) == regist.end()){
                regist.push_back(path);    
            }
        }

        auto contains(const std::string& path) const -> bool{
            std::shared_lock lock(mx);
            if (std::find(regist.begin(), regist.end(), path) != regist.end())
                return true;
            return false;
        }

        auto remove_all() -> std::size_t{
            std::vector<std::string> tmp;
            {
                std::unique_lock lock(mx);
                tmp.swap(regist);
            }
            std::error_code ec;
            std::size_t removed = 0;
            for (const auto& path : tmp){
                auto st = std::filesystem::symlink_status(path, ec);
                if (!ec && st.type() == std::filesystem::file_type::fifo) {
                    if (std::filesystem::remove(path, ec))
                        ++removed;
                }
            }
            return removed;
        }
        auto size() const{
            std::shared_lock lock(mx);
            return regist.size();
        }
        ~IpcPaths(){
            remove_all();
        }
};