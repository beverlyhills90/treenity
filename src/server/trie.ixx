export module trie;

import std;

class Node{
    public:
        char character;
        Node* parent_ptr;
        std::vector<std::unique_ptr<Node>> children;
        std::vector<std::string> subs;
        Node(char c, Node* parent):character(c),parent_ptr(parent) {}
};


auto contains_char(Node* node,char c) -> Node *{
    for (const auto& child : node->children) {
        if (child->character == c)
            return child.get();
    }
    return std::nullptr_t();
}

export class Trie{
    private:
        std::unique_ptr<Node> root;
        
    public:
        Trie() {
            root = std::make_unique<Node>('\0',std::nullptr_t());
        }
        
        auto insert(std::string_view prefix,std::string_view subscriber) -> bool{
            auto node = root.get();
            for (char c : prefix){
                if (auto cont = contains_char(node, c); cont){
                    node = cont;
                }
                else {
                    auto& new_node = node->children.emplace_back(std::make_unique<Node>(c, node));
                    node = new_node.get();
                }
            }
            if (std::ranges::contains(node->subs, subscriber))
                return false;
            node->subs.push_back(std::string{subscriber});
            return true;
        }
        
        auto get(std::string_view key) -> std::vector<std::string>{
            auto subscribers = std::vector<std::string>{};
            auto node = root.get();
            for (char c : key){
                subscribers.insert(subscribers.end(), node->subs.begin(), node->subs.end());
                if (auto next = contains_char(node, c); next){
                    node = next;
                }
                else {
                    return subscribers;
                }
            }
            subscribers.insert(subscribers.end(), node->subs.begin(), node->subs.end());
            return subscribers;
        }
        
        auto remove(std::string_view prefix,std::string_view subscriber) -> bool{
            auto node = root.get();
            for (char c : prefix){
                if (auto cont = contains_char(node, c); cont)
                    node = cont;
                else
                    return false;
            }
            auto removed = std::erase_if(node->subs,[subscriber](const auto& sub){
                return sub == subscriber;
            });           
            while (node->parent_ptr && node->children.empty() && node->subs.empty()) {
                auto tmp_parent = node->parent_ptr;
                std::erase_if(tmp_parent->children,[node](const auto& child_ptr){
                    return child_ptr.get() == node;
                });
                node = tmp_parent;
            }
            return removed > 0;
        }
        
        auto empty() -> bool{
            if (root->children.empty() && root->subs.empty())
                return true;
            return false;
        }
};
