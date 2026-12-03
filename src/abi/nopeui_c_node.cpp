// one node tree: children, properties, focus, events and dump.

#include "nopeui_c_internal.h"

using namespace nopeui_c_detail;

extern "C" {

nopeui_result nopeui_node_create(nopeui_str type_name, nopeui_node* node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node output is required");
    }
    *node = nullptr;
    Ref<Element> created = CreateByType(Widen(type_name));
    if (!created) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown node type");
    }
    created->AddRef();
    *node = ToNode(created.Get());
    return Succeed();
}

nopeui_node nopeui_node_retain(nopeui_node node) {
    if (node != nullptr) {
        ToElement(node)->AddRef();
    }
    return node;
}

void nopeui_node_release(nopeui_node node) {
    if (node != nullptr) {
        ToElement(node)->Release();
    }
}

nopeui_result nopeui_node_append_child(nopeui_node parent, nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    Element* parent_element = ToElement(parent);
    if (!AppendChild(parent_element, ToElement(child))) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the parent takes no children");
    }
    return Succeed();
}

nopeui_result nopeui_node_insert_child(nopeui_node parent, uint32_t index,
                                       nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    // The handle is consumed only when the container accepts it, so the range
    // is checked against the tree first.
    Element* element = ToElement(parent);
    std::vector<Element*> children;
    element->CollectChildren(children);
    if (index > children.size()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index is out of range");
    }
    if (!element->InsertChild(index, Ref<Element>(ToElement(child)))) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the parent rejects that index");
    }
    return Succeed();
}

nopeui_result nopeui_node_remove_child(nopeui_node parent, nopeui_node child) {
    if (parent == nullptr || child == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "parent and child are required");
    }
    Element* element = ToElement(child);
    // Take the reference before the container drops its own, otherwise the node
    // can reach zero and die before the caller gets a handle back.
    element->AddRef();
    if (!ToElement(parent)->RemoveChild(element)) {
        element->Release();
        return Fail(NOPEUI_ERROR_NOT_FOUND, "the child is not attached here");
    }
    return Succeed();
}

nopeui_result nopeui_node_clear_children(nopeui_node node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    ToElement(node)->ClearChildren();
    return Succeed();
}

uint32_t nopeui_node_child_count(nopeui_node node) {
    if (node == nullptr) {
        return 0;
    }
    std::vector<Element*> children;
    ToElement(node)->CollectChildren(children);
    return static_cast<uint32_t>(children.size());
}

nopeui_node nopeui_node_child(nopeui_node node, uint32_t index) {
    if (node == nullptr) {
        return nullptr;
    }
    std::vector<Element*> children;
    ToElement(node)->CollectChildren(children);
    if (index >= children.size()) {
        return nullptr;
    }
    return ToNode(children[index]);
}

nopeui_result nopeui_node_apply(nopeui_node node, const nopeui_prop* props, uint32_t count) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    if (props == nullptr && count != 0) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "properties are required");
    }
    Element* element = ToElement(node);
    for (uint32_t index = 0; index < count; ++index) {
        nopeui::PropertyValue value;
        if (!ValueToProperty(props[index].value, &value)) {
            return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "unsupported property value");
        }
        if (!element->SetProperty(Widen(props[index].name), value)) {
            return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
        }
    }
    return Succeed();
}

nopeui_result nopeui_node_set_str(nopeui_node node, nopeui_str name, nopeui_str value) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_TEXT, {}}};
    write.value.as.text = value;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_number(nopeui_node node, nopeui_str name, double value) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_NUMBER, {}}};
    write.value.as.number = value;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_bool(nopeui_node node, nopeui_str name, int32_t value) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_BOOLEAN, {}}};
    write.value.as.boolean = value;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_color(nopeui_node node, nopeui_str name, uint32_t argb) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_COLOR, {}}};
    write.value.as.color = argb;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_set_thickness(nopeui_node node, nopeui_str name,
                                        double left, double top, double right,
                                        double bottom) {
    nopeui_prop write{name, nopeui_value{NOPEUI_VALUE_THICKNESS, {}}};
    write.value.as.thickness.left = left;
    write.value.as.thickness.top = top;
    write.value.as.thickness.right = right;
    write.value.as.thickness.bottom = bottom;
    return nopeui_node_apply(node, &write, 1);
}

nopeui_result nopeui_node_get_str(nopeui_node node, nopeui_str name, nopeui_str* value) {
    if (node == nullptr || value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    std::wstring text;
    if (!property.AsString(&text)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a string");
    }
    *value = Borrow(std::move(text));
    return Succeed();
}

nopeui_result nopeui_node_get_number(nopeui_node node, nopeui_str name, double* value) {
    if (node == nullptr || value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    nopeui_value converted{};
    PropertyToValue(property, &converted);
    if (converted.kind != NOPEUI_VALUE_NUMBER) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a number");
    }
    *value = converted.as.number;
    return Succeed();
}

nopeui_result nopeui_node_get_bool(nopeui_node node, nopeui_str name, int32_t* value) {
    if (node == nullptr || value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    bool flag = false;
    if (!property.AsBool(&flag)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a boolean");
    }
    *value = flag ? 1 : 0;
    return Succeed();
}

nopeui_result nopeui_node_get_color(nopeui_node node, nopeui_str name, uint32_t* argb) {
    if (node == nullptr || argb == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and output are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    std::uint32_t color = 0;
    if (!property.AsColor(&color)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a color");
    }
    *argb = color;
    return Succeed();
}

nopeui_result nopeui_node_get_thickness(nopeui_node node, nopeui_str name, double* left,
                                        double* top, double* right, double* bottom) {
    if (node == nullptr || left == nullptr || top == nullptr || right == nullptr ||
        bottom == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and outputs are required");
    }
    nopeui::PropertyValue property;
    if (!ToElement(node)->GetProperty(Widen(name), &property)) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "unknown property");
    }
    nopeui::Thickness thickness;
    if (!property.AsThickness(&thickness)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "the property is not a thickness");
    }
    *left = thickness.left;
    *top = thickness.top;
    *right = thickness.right;
    *bottom = thickness.bottom;
    return Succeed();
}

nopeui_result nopeui_node_focus(nopeui_node node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    ToElement(node)->RequestFocus();
    return Succeed();
}

nopeui_result nopeui_node_invalidate(nopeui_node node) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    ToElement(node)->Invalidate();
    return Succeed();
}

nopeui_result nopeui_node_on(nopeui_node node, nopeui_event_kind kind,
                            nopeui_event_fn callback, void* user) {
    if (node == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node must not be null");
    }
    Element* element = ToElement(node);
    if (callback == nullptr) {
        g_subscriptions.erase(element);
        return Succeed();
    }
    if (kind != NOPEUI_EVENT_CLICK) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "only click is wired in this build");
    }
    auto* button = dynamic_cast<nopeui::Button*>(element);
    if (button == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the node is not clickable");
    }
    auto subscription = button->SubscribeClick([element, callback, user]() {
        nopeui_event event{};
        event.size = sizeof(nopeui_event);
        event.kind = NOPEUI_EVENT_CLICK;
        event.target = ToNode(element);
        callback(user, &event);
    });
    g_subscriptions[element].push_back(std::move(subscription));
    return Succeed();
}

nopeui_result nopeui_node_dump(nopeui_node node, nopeui_str* dump) {
    if (node == nullptr || dump == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "node and dump are required");
    }
    std::wstring text;
    DumpNode(ToElement(node), 0, &text);
    *dump = Borrow(std::move(text));
    return Succeed();
}


}  // extern "C"
