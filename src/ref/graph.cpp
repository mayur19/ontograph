#include "ref/graph.h"

namespace og::ref {

Status Graph::add_object(uint64_t id, uint16_t type, std::vector<Value> props) {
  if (type >= schema_->types().size()) return Status(Code::Schema, "unknown type id " + std::to_string(type));
  if (by_id_.count(id)) return Status(Code::InvalidArgument, "duplicate object id " + std::to_string(id));
  props.resize(schema_->type(type).props.size());
  by_id_[id] = objects_.size();
  objects_.push_back(Object{id, type, std::move(props)});
  return Status::ok();
}

Status Graph::add_link(uint64_t src, uint16_t link, uint64_t dst) {
  if (link >= 64 || link >= schema_->link_types().size()) return Status(Code::Schema, "unknown link id");
  if (!by_id_.count(src) || !by_id_.count(dst)) return Status(Code::NotFound, "link endpoint does not exist");
  auto& outs = out_[key(src, link)];
  for (uint64_t d : outs)
    if (d == dst) return Status(Code::InvalidArgument, "duplicate link");
  outs.push_back(dst);
  in_[key(dst, link)].push_back(src);
  ++links_;
  return Status::ok();
}

const Object* Graph::find(uint64_t id) const {
  auto it = by_id_.find(id);
  return it == by_id_.end() ? nullptr : &objects_[it->second];
}

const std::vector<uint64_t>& Graph::neighbors(uint64_t id, uint16_t link, q::Dir dir) const {
  static const std::vector<uint64_t> kEmpty;
  const auto& m = dir == q::Dir::Out ? out_ : in_;
  auto it = m.find(key(id, link));
  return it == m.end() ? kEmpty : it->second;
}

Result<Graph> build_graph(const Generator& gen) {
  Graph g(gen.schema());
  Status st;
  gen.for_each_object([&](const ObjectRecord& r) {
    if (!st.is_ok()) return;
    std::vector<Value> props;
    for (const auto& p : r.props) props.push_back(p.second);
    st = g.add_object(r.id, r.type, std::move(props));
  });
  if (!st.is_ok()) return st;
  gen.for_each_link([&](const GenLink& l) {
    if (st.is_ok()) st = g.add_link(l.src, l.link, l.dst);
  });
  if (!st.is_ok()) return st;
  return g;
}

}  // namespace og::ref
