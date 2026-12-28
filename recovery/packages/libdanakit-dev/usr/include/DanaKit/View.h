// DanaKit — views and controls. Views are shared; a container keeps its children alive.
#pragma once
#include "Action.h"
#include "Paint.h"

namespace Dana {

class Window;

class DANA_API View : public std::enable_shared_from_this<View> {
public:
    struct Impl;
    virtual ~View();
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    void setVisible(bool);
    bool visible() const;
    void setEnabled(bool);
    void setToolTip(const std::string&);
    /// Name and description exposed to assistive technology.
    void setAccessible(const std::string& name, const std::string& description = {});
    void setFixedSize(double w, double h); ///< a negative value leaves that axis free
    void setMinimumSize(double w, double h);
    void setWidthRange(double least, double most); ///< grows and shrinks with its row between these
    void focus();
    bool focused() const;
    void update();
    Size size() const;
    Point toGlobal(Point) const;
    bool rtl() const;
    /// Files dropped on this view. Return true when accepted.
    void onDropFiles(std::function<bool(const std::vector<std::string>& paths, Point)>);
    Impl* impl() const { return d.get(); }
protected:
    explicit View(Impl*);
    std::unique_ptr<Impl> d;
};
using ViewPtr = std::shared_ptr<View>;

/// Lays children out along one axis.
class DANA_API Stack : public View {
public:
    static std::shared_ptr<Stack> vertical(double spacing = 8, double margin = 0);
    static std::shared_ptr<Stack> horizontal(double spacing = 8, double margin = 0);
    Stack& add(ViewPtr, int grow = 0);
    Stack& addAligned(ViewPtr, Align);
    Stack& space(double points);
    Stack& stretch(int grow = 1);
    Stack& separator();
    void setMargins(double left, double top, double right, double bottom);
    void setBackdrop(const Image&); ///< drawn behind the children, scaled to cover
    void setGlass(double radius); ///< glass panel behind the children
    void onBackgroundPress(std::function<void()>); ///< a click that no child took
    void clear();
private:
    using View::View;
};

/// A titled, rounded group used by settings pages.
class DANA_API Group : public View {
public:
    static std::shared_ptr<Group> create(const std::string& title = {});
    Group& row(const std::string& label, ViewPtr control, const std::string& detail = {});
    Group& add(ViewPtr);
private:
    using View::View;
};

class DANA_API ScrollView : public View {
public:
    static std::shared_ptr<ScrollView> create(ViewPtr content);
    void setContent(ViewPtr);
private:
    using View::View;
};

/// Shows exactly one of its pages.
class DANA_API Pages : public View {
public:
    static std::shared_ptr<Pages> create();
    int add(ViewPtr);
    void show(int index);
    int current() const;
private:
    using View::View;
};

class DANA_API Label : public View {
public:
    static std::shared_ptr<Label> create(const std::string& text, Font = {});
    Label& setText(const std::string&);
    Label& setSecondary(bool = true);
    Label& setColor(Color);
    Label& setAlign(Align);
    Label& setWrap(bool);
    std::string text() const;
private:
    using View::View;
};

class DANA_API Button : public View {
public:
    enum class Style { Standard, Prominent, Plain, Toolbar, Destructive };
    static std::shared_ptr<Button> create(const std::string& title, std::function<void()> click, Style = Style::Standard);
    static std::shared_ptr<Button> symbol(const std::string& symbol, const std::string& accessibleName, std::function<void()> click, Style = Style::Toolbar);
    /// Follows the action's title, enabled and checked state.
    static std::shared_ptr<Button> forAction(ActionPtr, Style = Style::Toolbar);
    Button& setTitle(const std::string&);
    Button& setSymbol(const std::string&);
    Button& setSelected(bool);
    Button& setDefault(bool = true);
    void click();
private:
    using View::View;
};

/// A mutually exclusive set of titles or symbols.
class DANA_API Segmented : public View {
public:
    static std::shared_ptr<Segmented> create(const std::vector<std::string>& titlesOrSymbols, int selected, std::function<void(int)>);
    void select(int);
    int selected() const;
private:
    using View::View;
};

class DANA_API Choice : public View {
public:
    static std::shared_ptr<Choice> create(const std::vector<std::string>& options, int selected, std::function<void(int)>);
    void select(int);
    int selected() const;
private:
    using View::View;
};

class DANA_API TextField : public View {
public:
    static std::shared_ptr<TextField> create(const std::string& placeholder = {});
    std::string text() const;
    void setText(const std::string&);
    void setPlaceholder(const std::string&);
    void selectAll();
    TextField& onChange(std::function<void(const std::string&)>);
    TextField& onSubmit(std::function<void()>);
    TextField& onCancel(std::function<void()>);
    /// Up/Down arrows, delivered as -1/+1; used by search lists.
    TextField& onMove(std::function<void(int)>);
protected:
    using View::View;
};
class DANA_API SearchField : public TextField {
public:
    static std::shared_ptr<SearchField> create(const std::string& placeholder = {});
private:
    using TextField::TextField;
};
/// Text is never exposed to undo, clipboard, logs or accessibility values.
class DANA_API SecureField : public TextField {
public:
    static std::shared_ptr<SecureField> create(const std::string& placeholder = {});
    /// Overwrites the visible buffer before clearing it.
    void wipe();
private:
    using TextField::TextField;
};

class DANA_API Switch : public View {
public:
    static std::shared_ptr<Switch> create(bool on, std::function<void(bool)>);
    bool on() const;
    void setOn(bool); ///< does not call the handler
private:
    using View::View;
};

class DANA_API Slider : public View {
public:
    static std::shared_ptr<Slider> create(double min, double max, double value, std::function<void(double)>);
    double value() const;
    void setValue(double); ///< does not call the handler
private:
    using View::View;
};

class DANA_API Progress : public View {
public:
    static std::shared_ptr<Progress> create();
    void set(double fraction); ///< a negative value means the amount of work is unknown
private:
    using View::View;
};

/// Multi-line editor backed by the platform text engine (bidi, input methods, accessibility).
class DANA_API TextEditor : public View {
public:
    static std::shared_ptr<TextEditor> create();
    std::string text() const;
    void setText(const std::string&);
    bool hasSelection() const;
    std::string selectedText() const;
    /// Replaces the selection as one undoable step and keeps the new text selected.
    void replaceSelection(const std::string&);
    int cursor() const;
    void setCursor(int position);
    void setReadOnly(bool);
    void setFont(Font);
    void find(const std::string&, bool backwards = false);
    bool canUndo() const;
    bool canRedo() const;
    TextEditor& onChange(std::function<void()>);
    TextEditor& onSelectionChange(std::function<void()>);
    void* editorForEditMenu() const; ///< opaque; used by the standard Edit menu
private:
    using View::View;
};

struct Item {
    std::string id, title, subtitle, icon, path;
    std::vector<std::string> columns; ///< values for the columns after the title
    bool header = false, enabled = true;
    int depth = 0;
    bool expandable = false, expanded = false; ///< disclosure triangle, List only
    std::vector<Color> dots; ///< small colour marks beside the title
};

/// Shared behaviour of List and Grid.
class DANA_API ItemView : public View {
public:
    void setItems(std::vector<Item>);
    const std::vector<Item>& items() const;
    std::vector<std::string> selection() const;
    void select(const std::vector<std::string>& ids);
    void setMultiple(bool);
    void rename(const std::string& id);
    void scrollTo(const std::string& id);
    ItemView& onSelect(std::function<void()>);
    ItemView& onActivate(std::function<void(const std::string& id)>);
    /// id is empty when the background was clicked.
    ItemView& onContextMenu(std::function<void(const std::string& id, Point global)>);
    ItemView& onRename(std::function<void(const std::string& id, const std::string& name)>);
    /// Files dropped on an item (or on the background when id is empty).
    ItemView& onDropOn(std::function<void(const std::string& id, const std::vector<std::string>& paths, bool copy)>);
    /// A drag rested on an item long enough to open it.
    ItemView& onSpring(std::function<void(const std::string& id)>);
    /// Allows dragging items that carry a path.
    void setDraggable(bool);
protected:
    using View::View;
};
class DANA_API List : public ItemView {
public:
    enum class Style { Content, Sidebar };
    static std::shared_ptr<List> create(Style = Style::Content);
    /// The first title names the item column. Widths apply to the following columns.
    void setColumns(const std::vector<std::string>& titles, const std::vector<int>& widths = {});
    void onSort(std::function<void(int column, bool ascending)>);
    /// Disclosure triangle pressed, or Right/Left arrow. With Option the whole subtree is meant.
    void onExpand(std::function<void(const std::string& id, bool open, bool all)>);
private:
    using ItemView::ItemView;
};
class DANA_API Grid : public ItemView {
public:
    static std::shared_ptr<Grid> create(double iconSize = 64);
    void setIconSize(double);
    /// Desktop style: transparent background, light text with a shadow, filled from the trailing edge.
    void setDesktop(bool);
private:
    using ItemView::ItemView;
};

class DANA_API SplitView : public View {
public:
    static std::shared_ptr<SplitView> create(ViewPtr first, ViewPtr second, double firstWidth);
private:
    using View::View;
};
/// Leading navigation column that runs to the window edges.
class DANA_API Sidebar : public View {
public:
    static std::shared_ptr<Sidebar> create(ViewPtr content, double width = 0);
private:
    using View::View;
};
class DANA_API Toolbar : public View {
public:
    static std::shared_ptr<Toolbar> create();
    Toolbar& add(ViewPtr);
    Toolbar& title(); ///< places the window title here
    Toolbar& flexibleSpace();
private:
    using View::View;
};

struct MouseEvent { Point pos, global; int button = 0; unsigned modifiers = 0; int clicks = 1; };
struct KeyEvent {
    enum Key { Other, Escape, Return, Tab, Space, Left, Right, Up, Down, Backspace, Delete, Home, End, PageUp, PageDown };
    Key key = Other; std::string text; unsigned modifiers = 0;
};

/// Custom-drawn view. Override paint() and the handlers you need.
class DANA_API Canvas : public View {
public:
    Canvas();
    virtual void paint(Painter&, Rect dirty) = 0;
    virtual void mousePress(const MouseEvent&) {}
    virtual void mouseMove(const MouseEvent&) {}
    virtual void mouseRelease(const MouseEvent&) {}
    virtual void mouseLeave() {}
    virtual void wheel(Point, double dx, double dy) { (void)dx; (void)dy; }
    virtual bool keyPress(const KeyEvent&) { return false; }
    virtual void resized() {}
    virtual void dragMove(const std::vector<std::string>& paths, Point) { (void)paths; }
    virtual bool drop(const std::vector<std::string>& paths, Point) { (void)paths; return false; }
    virtual void dragLeave() {}
    void setTracking(bool);  ///< deliver mouseMove without a pressed button
    void setAcceptsFocus(bool);
    void setAcceptsDrops(bool);
    /// Describes hand-drawn parts to assistive technology and to the test harness.
    struct Part { std::string name, role; Rect rect; std::function<void()> press; bool checked = false; };
    void setParts(std::vector<Part>);
};

} // namespace Dana
