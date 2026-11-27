#ifndef GUAYABA_ARDUINO_TUI_TREEMODEL_HPP
#define GUAYABA_ARDUINO_TUI_TREEMODEL_HPP

#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace gatu {

namespace fs = std::filesystem;

struct TreeNode {
    fs::path path;
    std::string name;
    bool is_dir = false;
    TreeNode* parent = nullptr;
    std::vector<std::unique_ptr<TreeNode>> children;
};

struct TreeRow {
    const TreeNode* node = nullptr;
    int depth = 0;
    bool expanded = false;
    bool has_children = false;
    std::string prefix; // box-drawing connectors, ready to prepend to the name
};

/*
    Filesystem tree restricted to directories, .ino and .cpp files.

    The model is UI-thread only: it scans, sorts (directories first, then
    case-insensitive alphabetical), expands/collapses and flattens into the rows
    a ListView can show. Expansion is keyed by path, so a rescan or a filter
    change keeps the shape the user built.
*/
class TreeModel {
public:
    TreeModel(fs::path root, int max_depth, bool show_hidden);

    void rescan();

    // Case-insensitive substring filter over file names. Directories stay as the
    // ancestors of a match, and every directory on a matching path is shown
    // expanded while the filter is active.
    void set_filter(std::string text);
    const std::string& filter() const { return filter_text; }

    const std::vector<TreeRow>& rows() const { return flattened; }
    int row_count() const { return static_cast<int>(flattened.size()); }
    int index_of(const fs::path& path) const;
    const TreeRow* row_at(int index) const;

    bool is_expanded(const fs::path& path) const;
    void set_expanded(const fs::path& path, bool expanded);
    void toggle(const fs::path& path);

    // Expands every ancestor of `path` so a preserved selection can be seen.
    void expand_to(const fs::path& path);

    const fs::path& root() const { return root_path; }
    std::string relative(const fs::path& path) const;

private:
    fs::path root_path;
    int max_depth = 4;
    bool show_hidden = false;

    std::unique_ptr<TreeNode> root_node;
    std::set<std::string> expanded_paths;
    std::string filter_text;
    std::vector<TreeRow> flattened;
    bool defaults_applied = false;

    void scan_directory(TreeNode& directory, int level);
    void rebuild_rows();
    bool node_matches(const TreeNode& node, bool parent_matches) const;
    void flatten(const TreeNode& parent, const std::string& prefix, int depth,
                 bool parent_matches, std::vector<TreeRow>& out) const;
    static std::string lower(std::string text);
    static bool is_sketch_file(const fs::path& path);
    static bool is_ignored_directory(const std::string& name);
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_TREEMODEL_HPP
