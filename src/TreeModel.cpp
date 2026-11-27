#include "TreeModel.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace gatu {

namespace {

std::string lower_copy(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool name_less(const std::unique_ptr<TreeNode>& left, const std::unique_ptr<TreeNode>& right) {
    if (left->is_dir != right->is_dir) return left->is_dir;

    const std::string left_lower = lower_copy(left->name);
    const std::string right_lower = lower_copy(right->name);
    if (left_lower != right_lower) return left_lower < right_lower;
    return left->name < right->name;
}

} // namespace

TreeModel::TreeModel(fs::path root, int max_depth, bool show_hidden)
    : root_path(std::move(root)), max_depth(max_depth), show_hidden(show_hidden) {
    rescan();
}

std::string TreeModel::lower(std::string text) {
    return lower_copy(std::move(text));
}

bool TreeModel::is_sketch_file(const fs::path& path) {
    const std::string extension = lower_copy(path.extension().string());
    return extension == ".ino" || extension == ".cpp";
}

bool TreeModel::is_ignored_directory(const std::string& name) {
    return name == "build" || name.rfind("build-", 0) == 0 || name == "node_modules";
}

void TreeModel::rescan() {
    auto fresh = std::make_unique<TreeNode>();
    fresh->path = root_path;
    fresh->name = root_path.filename().empty() ? root_path.string() : root_path.filename().string();
    fresh->is_dir = true;

    std::error_code error;
    if (!fs::exists(root_path, error) || !fs::is_directory(root_path, error)) {
        root_node = std::move(fresh);
        flattened.clear();
        return;
    }

    scan_directory(*fresh, 0);

    // First scan: open the top two directory levels so the shape is visible
    // without pressing anything. Subsequent rescans keep exactly what the user
    // chose.
    if (!defaults_applied) {
        defaults_applied = true;
        for (const std::unique_ptr<TreeNode>& child : fresh->children) {
            if (!child->is_dir) continue;
            expanded_paths.insert(child->path.generic_string());
            for (const std::unique_ptr<TreeNode>& grandchild : child->children) {
                if (grandchild->is_dir) expanded_paths.insert(grandchild->path.generic_string());
            }
        }
    }

    root_node = std::move(fresh);
    rebuild_rows();
}

void TreeModel::scan_directory(TreeNode& directory, int level) {
    if (level > max_depth) return;

    std::error_code error;
    fs::directory_iterator iterator(directory.path, fs::directory_options::skip_permission_denied, error);
    if (error) return;

    for (const fs::directory_entry& entry : iterator) {
        const std::string name = entry.path().filename().string();
        if (!show_hidden && !name.empty() && name[0] == '.') continue;

        std::error_code status_error;
        const bool is_directory = entry.is_directory(status_error);
        if (status_error) continue;
        if (is_directory && is_ignored_directory(name)) continue;

        if (is_directory) {
            auto node = std::make_unique<TreeNode>();
            node->path = entry.path();
            node->name = name;
            node->is_dir = true;
            node->parent = &directory;
            scan_directory(*node, level + 1);
            directory.children.push_back(std::move(node));
            continue;
        }

        std::error_code file_error;
        if (!entry.is_regular_file(file_error) || file_error) continue;
        if (!is_sketch_file(entry.path())) continue;

        auto node = std::make_unique<TreeNode>();
        node->path = entry.path();
        node->name = name;
        node->is_dir = false;
        node->parent = &directory;
        directory.children.push_back(std::move(node));
    }

    std::sort(directory.children.begin(), directory.children.end(), name_less);
}

void TreeModel::set_filter(std::string text) {
    filter_text = lower(std::move(text));
    rebuild_rows();
}

bool TreeModel::node_matches(const TreeNode& node, bool parent_matches) const {
    if (filter_text.empty() || parent_matches) return true;
    if (lower(node.name).find(filter_text) != std::string::npos) return true;
    if (!node.is_dir) return false;

    for (const std::unique_ptr<TreeNode>& child : node.children) {
        if (node_matches(*child, false)) return true;
    }
    return false;
}

void TreeModel::flatten(const TreeNode& parent, const std::string& prefix, int depth,
                        bool parent_matches, std::vector<TreeRow>& out) const {
    std::vector<const TreeNode*> visible;
    visible.reserve(parent.children.size());

    for (const std::unique_ptr<TreeNode>& child : parent.children) {
        if (node_matches(*child, parent_matches)) visible.push_back(child.get());
    }

    for (std::size_t index = 0; index < visible.size(); ++index) {
        const TreeNode& node = *visible[index];
        const bool last = index + 1 == visible.size();

        TreeRow row;
        row.node = &node;
        row.depth = depth;
        row.prefix = prefix + (last ? "└─ " : "├─ ");

        const bool matches = !filter_text.empty() && node.is_dir
            && lower(node.name).find(filter_text) != std::string::npos;
        const bool forced_open = !filter_text.empty();
        const bool expanded = node.is_dir
            && (forced_open || matches || is_expanded(node.path));

        row.expanded = expanded;
        row.has_children = node.is_dir && !node.children.empty();
        out.push_back(std::move(row));

        if (node.is_dir && expanded) {
            flatten(node, prefix + (last ? "   " : "│  "), depth + 1, parent_matches || matches, out);
        }
    }
}

void TreeModel::rebuild_rows() {
    flattened.clear();
    if (root_node == nullptr) return;
    flatten(*root_node, "", 0, false, flattened);
}

int TreeModel::index_of(const fs::path& path) const {
    for (std::size_t index = 0; index < flattened.size(); ++index) {
        if (flattened[index].node->path == path) return static_cast<int>(index);
    }
    return -1;
}

const TreeRow* TreeModel::row_at(int index) const {
    if (index < 0 || index >= static_cast<int>(flattened.size())) return nullptr;
    return &flattened[static_cast<std::size_t>(index)];
}

bool TreeModel::is_expanded(const fs::path& path) const {
    return expanded_paths.count(path.generic_string()) != 0;
}

void TreeModel::set_expanded(const fs::path& path, bool expanded) {
    if (expanded) {
        expanded_paths.insert(path.generic_string());
    } else {
        expanded_paths.erase(path.generic_string());
    }
    rebuild_rows();
}

void TreeModel::toggle(const fs::path& path) {
    set_expanded(path, !is_expanded(path));
}

void TreeModel::expand_to(const fs::path& path) {
    fs::path current = path.parent_path();
    while (!current.empty() && current != root_path && current != current.root_path()) {
        expanded_paths.insert(current.generic_string());
        current = current.parent_path();
    }
    rebuild_rows();
}

std::string TreeModel::relative(const fs::path& path) const {
    std::error_code error;
    const fs::path relative_path = fs::relative(path, root_path, error);
    if (error) return path.string();
    return relative_path.generic_string();
}

} // namespace gatu
