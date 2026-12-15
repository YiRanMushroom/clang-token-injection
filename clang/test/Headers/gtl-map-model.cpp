// <gtl/map> and <gtl/hash_map> (recon/spec/behavior.md 17.6) against a plain
// model (a std::vector of pairs searched linearly): random insertions and
// erases (by key, by position, by range), ranges and initializer lists with
// repeated keys, string keys (a key moved from would show), and a hash that
// collides on purpose so that erase moves slots back within a cluster.
// Iterators are used as forward iterators (hash_map's are, as
// std::unordered_map's).
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s

#include <gtl/hash_map>
#include <gtl/map>
#include <iterator>
#include <string>
#include <vector>

struct Lcg {
  unsigned long long s;
  constexpr unsigned next(unsigned n) {
    s = s * 6364136223846793005ull + 1442695040888963407ull;
    return unsigned(s >> 33) % n;
  }
};

// Four buckets for every key: long clusters.
struct Collide {
  constexpr std::size_t operator()(int k) const { return std::size_t(k % 4); }
};

using Model = std::vector<std::pair<int, int>>;

constexpr std::size_t modelFind(const Model &m, int k) {
  for (std::size_t i = 0; i < m.size(); ++i)
    if (m[i].first == k)
      return i;
  return m.size();
}

// The model keeps insertion order (hash_map's); sorted() gives map's order.
constexpr Model sorted(Model m) {
  for (std::size_t i = 1; i < m.size(); ++i)
    for (std::size_t j = i; j > 0 && m[j - 1].first > m[j].first; --j)
      std::swap(m[j - 1], m[j]);
  return m;
}

template <class M> consteval bool same(const M &g, const Model &m) {
  if (g.size() != m.size())
    return false;
  std::size_t i = 0;
  for (auto [k, v] : g) {
    if (k != m[i].first || v != m[i].second)
      return false;
    ++i;
  }
  for (auto [k, v] : m)
    if (!g.contains(k) || g.at(k) != v)
      return false;
  return true;
}

// Steps of random operations; Ordered: gtl::map (compared with the sorted
// model), else a hash map (compared in insertion order).
template <class M, bool Ordered> consteval bool run(unsigned long long seed) {
  Lcg r{seed};
  M g;
  Model m;
  for (int step = 0; step < 300; ++step) {
    int k = int(r.next(40));
    switch (r.next(7)) {
    case 0:
    case 1: { // insert or assign through operator[]
      int v = int(r.next(1000));
      g[k] = v;
      std::size_t i = modelFind(m, k);
      if (i == m.size())
        m.push_back({k, v});
      else
        m[i].second = v;
      break;
    }
    case 2: { // try_emplace: an existing key keeps its value
      bool in = modelFind(m, k) != m.size();
      if (g.try_emplace(k, step).second == in)
        return false;
      if (!in)
        m.push_back({k, step});
      break;
    }
    case 3: { // erase by key
      std::size_t i = modelFind(m, k);
      if (g.erase(k) != (i != m.size() ? 1u : 0u))
        return false;
      if (i != m.size())
        m.erase(m.begin() + i);
      break;
    }
    case 4: { // erase by position: the next one is returned
      if (g.empty())
        break;
      auto it = std::next(g.begin(), r.next(unsigned(g.size())));
      int key = it->first;
      auto next = g.erase(it);
      m.erase(m.begin() + modelFind(m, key));
      Model o = Ordered ? sorted(m) : m;
      std::size_t at = std::size_t(std::distance(g.begin(), next));
      if (at > o.size() || (at != o.size() && next->first != o[at].first))
        return false;
      break;
    }
    case 5: { // erase a range of up to 4
      if (g.empty())
        break;
      std::size_t b = r.next(unsigned(g.size()));
      std::size_t n = r.next(5);
      if (b + n > g.size())
        n = g.size() - b;
      std::vector<int> keys;
      for (std::size_t i = b; i < b + n; ++i)
        keys.push_back(std::next(g.begin(), i)->first);
      auto next = g.erase(std::next(g.cbegin(), b), std::next(g.cbegin(), b + n));
      if (std::size_t(std::distance(g.begin(), next)) != b)
        return false;
      for (int key : keys)
        m.erase(m.begin() + modelFind(m, key));
      break;
    }
    case 6: { // insert a range with repeated keys: the first of each counts
      std::vector<std::pair<int, int>> add;
      for (int i = 0, n = int(r.next(6)); i < n; ++i)
        add.push_back({int(r.next(40)), int(r.next(1000))});
      g.insert(add.begin(), add.end());
      for (auto p : add)
        if (modelFind(m, p.first) == m.size())
          m.push_back(p);
      break;
    }
    }
    if (!same(g, Ordered ? sorted(m) : m))
      return false;
  }
  return true;
}

static_assert(run<gtl::map<int, int>, true>(1));
static_assert(run<gtl::map<int, int>, true>(2));
static_assert(run<gtl::hash_map<int, int>, false>(1));
static_assert(run<gtl::hash_map<int, int>, false>(2));
static_assert(run<gtl::hash_map<int, int, Collide>, false>(1));
static_assert(run<gtl::hash_map<int, int, Collide>, false>(3));

// Initializer lists: sorted once and merged; the first of a repeated key wins.
// String keys: a key moved from in the merge would be empty.
consteval bool lists() {
  gtl::map<std::string, int> m{{"pear", 1}, {"apple", 2}, {"pear", 3}, {"fig", 4}, {"apple", 5}};
  if (m.size() != 3 || m.at("pear") != 1 || m.at("apple") != 2 || m.at("fig") != 4 ||
      m.begin()->first != "apple")
    return false;
  m.insert({{"fig", 9}, {"kiwi", 6}, {"banana", 7}, {"kiwi", 8}});
  std::string order;
  for (auto &[k, v] : m)
    order += k + "=" + char('0' + v) + ";";
  if (order != "apple=2;banana=7;fig=4;kiwi=6;pear=1;")
    return false;
  gtl::hash_map<std::string, int> h{{"b", 1}, {"a", 2}, {"b", 3}};
  std::string horder;
  for (auto &[k, v] : h)
    horder += k + "=" + char('0' + v) + ";";
  return horder == "b=1;a=2;";
}
static_assert(lists());

// it = erase(it) over the whole map, every other entry erased: the dead
// entries pass half on the way, so the entries are compacted under the loop,
// and the iterator erase returns follows them.
template <class M> consteval bool eraseWhileIterating() {
  M g;
  for (int i = 0; i < 100; ++i)
    g[i * 7] = i;
  int seen = 0;
  for (auto it = g.begin(); it != g.end(); ++seen)
    if (it->second % 2 == 0)
      it = g.erase(it);
    else
      ++it;
  if (seen != 100 || g.size() != 50)
    return false;
  int expect = 1;
  for (auto [k, v] : g) {
    if (v != expect || k != expect * 7)
      return false;
    expect += 2;
  }
  for (auto it = g.begin(); it != g.end();)
    it = g.erase(it);
  return g.empty() && g.begin() == g.end() && !g.contains(7);
}
static_assert(eraseWhileIterating<gtl::hash_map<int, int>>());
static_assert(eraseWhileIterating<gtl::hash_map<int, int, Collide>>());
static_assert(eraseWhileIterating<gtl::map<int, int>>());
