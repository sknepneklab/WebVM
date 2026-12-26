#include "wet_friction.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

#include <Eigen/SparseCholesky>
#include <Eigen/SparseCore>

namespace webvm
{

  namespace
  {
    // Work needed for new factors, in units of one iteration of the solver.
    constexpr double factor_cost = 9.0;
    constexpr int most_iterations = 200;
    constexpr double small = 1e-7;

    using Matrix = Eigen::SparseMatrix<double>;
    using Velocities = Eigen::Matrix<double, Eigen::Dynamic, 2>;            // x and y are independent of each other
  }

  //! Who rubs against whom. Vertices and cells are counted without gaps.
  struct WetFriction::Network
  {
    struct Pair
    {
      int a, b;
      double friction;
    };

    std::vector<VH> vertex;
    std::vector<int> start{0}, corner;             //!< Vertices of cell c: corner[start[c]] to corner[start[c + 1] - 1]
    std::vector<double> shape;                     //!< By cell
    std::vector<Pair> contacts, sides;             //!< Between cells, and between vertices
    std::vector<int> unknown;                      //!< Place of a vertex among the unknowns; -1 if its velocity is given
    std::vector<std::vector<int>> afloat;          //!< Groups of vertices that nothing holds. The first of each is not an unknown
    int unknowns = 0;
    double surface = 0.0;

    int cells() const { return static_cast<int>(shape.size()); }
    int sides_of(int c) const { return start[c + 1] - start[c]; }

    //! out = D v
    void apply(const Velocities& v, Velocities& out) const
    {
      using Row = Eigen::RowVector2d;
      out = surface*v;
      static thread_local std::vector<Row> mean, pull;
      mean.assign(cells(), Row::Zero());
      pull.assign(cells(), Row::Zero());
      for (int c = 0; c < cells(); c++)
      {
        for (int k = start[c]; k < start[c + 1]; k++)
          mean[c] += v.row(corner[k]);
        mean[c] /= sides_of(c);
        pull[c] = -shape[c]*mean[c];
      }
      for (const Pair& p : contacts)
      {
        const Row f = p.friction*(mean[p.a] - mean[p.b]);
        pull[p.a] += f;
        pull[p.b] -= f;
      }
      for (int c = 0; c < cells(); c++)
      {
        const double share = 1.0/sides_of(c);
        for (int k = start[c]; k < start[c + 1]; k++)
          out.row(corner[k]) += share*(pull[c] + shape[c]*v.row(corner[k]));
      }
      for (const Pair& p : sides)
      {
        const Row f = p.friction*(v.row(p.a) - v.row(p.b));
        out.row(p.a) += f;
        out.row(p.b) -= f;
      }
    }

    //! What friction would push along x if the vertices only followed a shear of the box with rate one.
    Eigen::VectorXd against_shear(const Box& box) const
    {
      Eigen::VectorXd out = Eigen::VectorXd::Zero(vertex.size());
      std::vector<double> mean(cells()), pull(cells(), 0.0);
      std::vector<Vec> middle(cells());
      std::vector<double> y(corner.size());                         // of the corners, seen from the first one of the cell
      for (int c = 0; c < cells(); c++)
      {
        Vec r, sum;
        for (int k = start[c]; k < start[c + 1]; k++)
        {
          if (k > start[c])
            r += box.min_image(vertex[corner[k]]->r - vertex[corner[k - 1]]->r);
          y[k] = r.y;
          sum += r;
        }
        sum = (1.0/sides_of(c))*sum;
        mean[c] = sum.y;
        middle[c] = vertex[corner[start[c]]]->r + sum;
      }
      for (const Pair& p : contacts)
      {
        const double f = p.friction*box.min_image(middle[p.a] - middle[p.b]).y;
        pull[p.a] += f;
        pull[p.b] -= f;
      }
      for (int c = 0; c < cells(); c++)
        for (int k = start[c]; k < start[c + 1]; k++)
          out[corner[k]] += (pull[c] + shape[c]*(y[k] - mean[c]))/sides_of(c);
      for (const Pair& p : sides)
      {
        const double f = p.friction*box.min_image(vertex[p.a]->r - vertex[p.b]->r).y;
        out[p.a] += f;
        out[p.b] -= f;
      }
      return out;
    }

    //! Lower half of a larger matrix that is much sparser than D.
    /*! Averages over cells make D rather full. Here the mean velocities V of the
     *  cells are unknowns of their own, next to those of the vertices, and
     *  multipliers make sure that they are the means:
     *
     *     minimise  sum_c eta_c/n_c sum_k |v_k - V_c|^2 + (other friction)   with  V_c = mean of v_k.
     *
     *  Without the two small numbers, solving for v gives the same as D. They keep
     *  the factors well defined whatever the order of elimination. The result is
     *  slightly off, but it is still that of a symmetric and positive matrix, so
     *  it can be used to precondition D.
     */
    Matrix matrix() const
    {
      double largest = surface;
      for (double x : shape)
        largest = std::max(largest, x);
      for (const auto* pairs : {&contacts, &sides})
        for (const Pair& p : *pairs)
          largest = std::max(largest, p.friction);

      std::vector<Eigen::Triplet<double>> entries;
      entries.reserve(vertex.size() + 3*corner.size() + 3*cells() + 3*contacts.size() + 3*sides.size());
      auto add = [&](int i, int j, double value) { entries.emplace_back(std::max(i, j), std::min(i, j), value); };
      auto add_pair = [&](int i, int j, double friction)
      {
        if (i >= 0)
          add(i, i, friction);
        if (j >= 0)
          add(j, j, friction);
        if (i >= 0 && j >= 0)
          add(i, j, -friction);
      };
      if (surface > 0.0)
        for (int i : unknown)
          if (i >= 0)
            add(i, i, surface);
      for (const Pair& p : sides)
        add_pair(unknown[p.a], unknown[p.b], p.friction);
      for (const Pair& p : contacts)
        add_pair(unknowns + p.a, unknowns + p.b, p.friction);
      for (int c = 0; c < cells(); c++)
      {
        const int mean = unknowns + c, multiplier = mean + cells();
        const double share = 1.0/sides_of(c);
        add(mean, mean, shape[c] + small*largest);
        add(multiplier, multiplier, -small/largest);
        add(multiplier, mean, -1.0);
        for (int k = start[c]; k < start[c + 1]; k++)
          if (const int i = unknown[corner[k]]; i >= 0)
          {
            add(i, i, share*shape[c]);
            add(mean, i, -share*shape[c]);
            add(multiplier, i, share);
          }
      }
      Matrix m(size(), size());
      m.setFromTriplets(entries.begin(), entries.end());
      return m;
    }

    int size() const { return unknowns + 2*cells(); }
  };

  struct WetFriction::Solver
  {
    Eigen::SimplicialLDLT<Matrix, Eigen::Lower> factors;
    std::vector<int> unknown;                      //!< The unknowns the factors were made for
    bool usable = false;
    double work = 0.0;                             //!< Done since the factors were made, that of making them included
    long solves = 0;
    Velocities last;                               //!< The last solution, for all vertices
  };

  WetFriction::WetFriction() : _network{std::make_unique<Network>()}, _solver{std::make_unique<Solver>()} { }
  WetFriction::~WetFriction() = default;

  void WetFriction::set(const std::string& name, int type, double value)
  {
    TypeParam* param = name == "contact" ? &_contact : name == "side" ? &_side : name == "shape" ? &_shape : nullptr;
    if (!param)
      throw std::invalid_argument("Unknown kind of friction: " + name);
    if (type < 0 || !(value >= 0.0) || !std::isfinite(value))
      throw std::invalid_argument("Friction must not be negative.");
    if ((*param)[type] == value)
      return;
    param->set(type, value);
    _known = false;
    _solver->usable = false;
  }

  double WetFriction::get(const std::string& name, int type) const
  {
    if (name != "contact" && name != "side" && name != "shape")
      throw std::invalid_argument("Unknown kind of friction: " + name);
    return (name == "contact" ? _contact : name == "side" ? _side : _shape)[type];
  }

  void WetFriction::build(Tissue& tissue, double surface)
  {
    Network& w = *_network;
    w = Network();
    w.surface = surface;
    std::vector<int> place, cell_place;
    for (VH vh : tissue.vertices())
    {
      place.resize(vh.idx() + 1, -1);
      place[vh.idx()] = static_cast<int>(w.vertex.size());
      w.vertex.push_back(vh);
    }
    const int n = static_cast<int>(w.vertex.size());
    std::vector<double> side(n, 0.0);
    std::vector<int> around(n, 0);

    // Vertices that friction ties together directly
    std::vector<int> group(n);
    std::iota(group.begin(), group.end(), 0);
    auto root = [&](int i)
    {
      while (group[i] != i)
        i = group[i] = group[group[i]];
      return i;
    };

    for (FH fh : tissue.faces())
    {
      if (!fh->is_cell())
        continue;
      const int type = fh->data().type;
      cell_place.resize(fh.idx() + 1, -1);
      cell_place[fh.idx()] = w.cells();
      for (HE he : tissue.around(fh))
      {
        const int i = place[he->from().idx()];
        w.corner.push_back(i);
        side[i] += _side[type];
        around[i]++;
        if (_shape[type] > 0.0)
          group[root(i)] = root(w.corner[w.start.back()]);
      }
      w.shape.push_back(_shape[type]);
      w.start.push_back(static_cast<int>(w.corner.size()));
    }
    for (int i = 0; i < n; i++)
      side[i] /= std::max(1, around[i]);
    for (EH eh : tissue.edges())
    {
      HE he = eh->he();
      const int i = place[he->from().idx()], j = place[he->to().idx()];
      FH a = he->face(), b = he->pair()->face();
      const double friction = 0.5*(side[i] + side[j]);
      if (friction > 0.0)
      {
        w.sides.push_back({i, j, friction});
        group[root(i)] = root(j);
      }
      if (!a->is_cell() || !b->is_cell() || a == b)
        continue;
      const double contact = 0.5*(_contact[a->data().type] + _contact[b->data().type]);
      if (contact > 0.0)
        w.contacts.push_back({cell_place[a.idx()], cell_place[b.idx()], contact});
    }

    // What is held in place, and what floats
    std::vector<char> held(n, surface > 0.0);
    for (int i = 0; i < n; i++)
      if (w.vertex[i]->fixed)
        held[root(i)] = 1;
    std::vector<int> number(n, -1);
    for (int i = 0; i < n; i++)
      if (!held[root(i)])
      {
        int& k = number[root(i)];
        if (k < 0)
        {
          k = static_cast<int>(w.afloat.size());
          w.afloat.emplace_back();
        }
        w.afloat[k].push_back(i);
      }

    // Friction between cells must leave each floating group free to move as a whole. If it does not, that group
    // is tied to others only through the means of cells, and the shapes of those cells are not damped.
    _problem.clear();
    bool loose = false;
    if (!w.afloat.empty())
    {
      std::vector<double> sum(w.afloat.size(), 0.0);
      for (const auto& p : w.contacts)
      {
        std::vector<int> touched;
        for (const auto& [c, sign] : {std::make_pair(p.a, 1.0), std::make_pair(p.b, -1.0)})
          for (int k = w.start[c]; k < w.start[c + 1]; k++)
            if (const int g = number[root(w.corner[k])]; g >= 0)
            {
              sum[g] += sign/w.sides_of(c);
              touched.push_back(g);
            }
        for (int g : touched)
        {
          loose = loose || std::abs(sum[g]) > 1e-12;
          sum[g] = 0.0;
        }
      }
      for (const auto& g : w.afloat)
        loose = loose || g.size() < 2;
    }
    if (loose)
      _problem = "Friction between cells alone does not damp changes of their shape. Add friction inside the cells, along their sides or with the surface.";

    w.unknown.assign(n, -1);
    for (int i = 0; i < n; i++)
      if (!w.vertex[i]->fixed && (held[root(i)] || w.afloat[number[root(i)]].front() != i))
        w.unknown[i] = w.unknowns++;
  }

  std::string WetFriction::solve(Tissue& tissue, double surface, std::uint32_t version, double shear_rate)
  {
    if (!_known || version != _version || surface != _surface)
    {
      if (surface != _surface)
        _solver->usable = false;
      build(tissue, surface);
      _known = true;
      _version = version;
      _surface = surface;
    }
    if (!_problem.empty())
      return _problem;
    const Network& w = *_network;
    Solver& s = *_solver;
    const int n = static_cast<int>(w.vertex.size());
    if (s.unknown != w.unknown)
      s.usable = false;

    Velocities force(n, 2);
    for (int i = 0; i < n; i++)
      force.row(i) << w.vertex[i]->data().force.x, w.vertex[i]->data().force.y;
    if (shear_rate != 0.0)
      force.col(0) -= shear_rate*w.against_shear(tissue.box());
    if (!force.allFinite())
      return "The force on a vertex is not a finite number.";
    for (const auto& g : w.afloat)
    {
      Eigen::RowVector2d net = Eigen::RowVector2d::Zero();
      for (int i : g)
        net += force.row(i);
      for (int i : g)
        force.row(i) -= net/g.size();
    }

    // Only the unknowns count. The velocity of all other vertices is zero.
    auto only_unknown = [&](Velocities& x)
    {
      for (int i = 0; i < n; i++)
        if (w.unknown[i] < 0)
          x.row(i).setZero();
    };
    only_unknown(force);
    const Eigen::RowVector2d goal = tolerance*force.colwise().norm();

    Velocities v = Velocities::Zero(n, 2), rest, z(n, 2), p, q, b, x;
    bool solved = false;
    for (int attempt = 0; attempt < 2 && !solved; attempt++)
    {
      const bool fresh = !s.usable;
      if (fresh)
      {
        s.factors.compute(w.matrix());
        if (s.factors.info() != Eigen::Success)
          return "The equations of wet friction have no solution.";
        s.unknown = w.unknown;
        s.usable = true;
        s.work = factor_cost;
        s.solves = 0;
        _factorisations++;
        v.setZero();
        rest = force;
      }
      else
      {
        v = s.last;                          // close to the answer, unless something was changed by hand
        only_unknown(v);
        w.apply(v, rest);
        rest = force - rest;
        only_unknown(rest);
      }
      auto approximate = [&]                 // z = (old D)^-1 rest, nearly
      {
        b.setZero(w.size(), 2);
        for (int i = 0; i < n; i++)
          if (w.unknown[i] >= 0)
            b.row(w.unknown[i]) = rest.row(i);
        x = s.factors.solve(b);
        for (int i = 0; i < n; i++)
          if (w.unknown[i] >= 0)
            z.row(i) = x.row(w.unknown[i]);
          else
            z.row(i).setZero();
      };
      auto close = [&] { return (rest.colwise().norm().array() <= goal.array()).all(); };

      Eigen::RowVector2d rz = Eigen::RowVector2d::Zero();
      int count = 0;
      while (!(solved = close()) && count < most_iterations)
      {
        approximate();
        const Eigen::RowVector2d now = rest.cwiseProduct(z).colwise().sum();
        for (int d = 0; d < 2; d++)
        {
          const double beta = count > 0 && rz[d] > 0.0 ? now[d]/rz[d] : 0.0;
          if (count == 0)
            p = z;
          else
            p.col(d) = z.col(d) + beta*p.col(d);
        }
        rz = now;
        w.apply(p, q);
        only_unknown(q);
        const Eigen::RowVector2d pq = p.cwiseProduct(q).colwise().sum();
        for (int d = 0; d < 2; d++)
          if (pq[d] > 0.0)
          {
            const double alpha = rz[d]/pq[d];
            v.col(d) += alpha*p.col(d);
            rest.col(d) -= alpha*q.col(d);
          }
        count++;
      }
      _iterations += count;
      s.solves++;
      s.work += count;
      // New factors pay off once a step costs more than the average since the last ones were made.
      if (!solved || (!fresh && count > s.work/s.solves))
        s.usable = false;
    }
    if (!solved || !v.allFinite())
      return "The equations of wet friction could not be solved.";
    s.last = v;

    for (const auto& g : w.afloat)
    {
      Eigen::RowVector2d mean = Eigen::RowVector2d::Zero();
      for (int i : g)
        mean += v.row(i);
      for (int i : g)
        v.row(i) -= mean/g.size();
    }
    for (int i = 0; i < n; i++)
      w.vertex[i]->data().vel = Vec(v(i, 0), v(i, 1));
    return "";
  }

  double WetFriction::power(Tissue& tissue, double surface)
  {
    build(tissue, surface);
    _known = false;
    const Network& w = *_network;
    Velocities v(w.vertex.size(), 2), f;
    for (std::size_t i = 0; i < w.vertex.size(); i++)
      v.row(i) << w.vertex[i]->data().vel.x, w.vertex[i]->data().vel.y;
    w.apply(v, f);
    return v.cwiseProduct(f).sum();
  }

  void WetFriction::add_stress(Tissue& tissue, double shear_rate) const
  {
    for (FH fh : tissue.faces())
      fh->data().viscous = SymTensor();
    if (!enabled)
      return;

    // Mean position and velocity of the vertices of each cell
    struct Mean
    {
      Vec r, v;
    };
    std::vector<Mean> mean;
    //! From the difference d of two velocities, and the distance q between the two places
    auto moment = [shear_rate](double friction, Vec d, const Vec& q)
    {
      d.x += shear_rate*q.y;
      return SymTensor{friction*q.x*d.x, 0.5*friction*(q.x*d.y + q.y*d.x), friction*q.y*d.y};
    };
    std::vector<double> side;
    std::vector<int> around;
    std::vector<Vec> corners;
    for (FH fh : tissue.faces())
    {
      if (!fh->is_cell())
        continue;
      corners.clear();
      Vec r, sum, v;
      for (HE he : tissue.around(fh))
      {
        corners.push_back(r);                     // seen from the first vertex, across the edges of the box
        sum += r;
        r += he->data().l;
        v += he->from()->data().vel;
        const int i = he->from().idx();
        if (i >= static_cast<int>(side.size()))
        {
          side.resize(i + 1, 0.0);
          around.resize(i + 1, 0);
        }
        side[i] += _side[fh->data().type];
        around[i]++;
      }
      const double share = 1.0/corners.size();
      const Vec middle = share*sum;
      v = share*v;
      mean.resize(std::max<std::size_t>(mean.size(), fh.idx() + 1));
      mean[fh.idx()] = {fh->he()->from()->r + middle, v};
      const double shape = _shape[fh->data().type];
      std::size_t k = 0;
      for (HE he : tissue.around(fh))
        fh->data().viscous += moment(share*shape, he->from()->data().vel - v, corners[k++] - middle);
    }
    for (EH eh : tissue.edges())
    {
      HE he = eh->he();
      FH a = he->face(), b = he->pair()->face();
      const int i = he->from().idx(), j = he->to().idx();
      SymTensor m = moment(0.5*(side[i]/around[i] + side[j]/around[j]), he->to()->data().vel - he->from()->data().vel, he->data().l);
      if (a->is_cell() && b->is_cell())
      {
        if (!(a == b))
        {
          const Mean &p = mean[a.idx()], &q = mean[b.idx()];
          m += moment(0.5*(_contact[a->data().type] + _contact[b->data().type]), p.v - q.v, tissue.box().min_image(p.r - q.r));
        }
        m = 0.5*m;
      }
      for (FH fh : {a, b})
        if (fh->is_cell())
          fh->data().viscous += m;
    }
    for (FH fh : tissue.faces())
      if (fh->is_cell())
        fh->data().viscous = fh->data().area > 0.0 ? (1.0/fh->data().area)*fh->data().viscous : SymTensor();
  }

}
