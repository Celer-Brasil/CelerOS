"""Especializa as duas travessias mais frequentes do Box2D no perfil S31."""

WORLD = "3rdparty/Box2D/Dynamics/b2World.cpp"
CONTACTS = "3rdparty/Box2D/Dynamics/b2ContactManager.cpp"
TREE = "3rdparty/Box2D/Collision/b2DynamicTree.cpp"
FIXTURE = "3rdparty/Box2D/Dynamics/b2Fixture.cpp"
RAYS = "game/detail/physics/ray_casts.cpp"
INDEX_FILES = (WORLD, TREE, FIXTURE, RAYS)


def replace(text, old, new):
    if text.count(old) != 1:
        raise ValueError("Box2D inesperado em " + old)
    return text.replace(old, new)


def specialize(header, signature, callback):
    start = header.index(signature)
    end = header.index("\n}", start) + 2
    return "// Adaptacao CelerOS S31 do Box2D\ntemplate <>\n" + replace(
        header[start:end], "T* callback", callback + "* callback"
    )


def traversal(header, name, callback, box):
    signature = "inline void b2DynamicTree::" + name + "(T* callback,"
    body = specialize(header, signature, callback)
    # Numa busca em profundidade a pilha tem no maximo um irmao por
    # nivel e o proximo no. A propria arvore mantem a altura da raiz.
    start = body.index("b2GrowableStack<int32, 256> stack;")
    end = body.index("const b2TreeNode* node =", start)
    body = (
        body[:start]
        + """if (m_root == b2_nullNode)
        return;
    int32 local[64];
    struct Extra {
        int32* data;
        ~Extra() { if (data) b2Free(data); }
    } extra{};
    const auto height = m_nodes[m_root].height;
    if (height >= 64)
        extra.data = static_cast<int32*>(b2Alloc(sizeof(int32) * (height + 1)));
    auto stack = extra.data ? extra.data : local;
    int32 depth = 1;
    stack[0] = m_root;
    while (depth)
    {
        int32 nodeId = stack[--depth];
        """
        + body[end:]
    )
    for child in ("child1", "child2"):
        body = replace(
            body, f"stack.Push(node->{child});", f"stack[depth++] = node->{child};"
        )
    # Mesma ordem e limites inclusivos de b2TestOverlap, sem as quatro subtracoes.
    body = replace(
        body,
        f"b2TestOverlap(node->aabb, {box})",
        f"""!({box}.lowerBound.x > node->aabb.upperBound.x ||
            {box}.lowerBound.y > node->aabb.upperBound.y ||
            node->aabb.lowerBound.x > {box}.upperBound.x ||
            node->aabb.lowerBound.y > {box}.upperBound.y)""",
    )
    if name == "RayCast":
        # Sem impacto o callback devolve a fracao que recebeu.
        body = replace(
            body, "if (value > 0.0f)", "if (value > 0.0f && value != maxFraction)"
        )
    return body


def filter_pairs(query, pairs):
    # Apenas o mundo da arena, com o filtro padrao do Box2D. A arvore
    # nao muda entre as consultas e a entrega dos pares ordenados.
    query = replace(
        query,
        "int32 local[64];",
        """auto* source = static_cast<b2FixtureProxy*>(m_nodes[callback->m_queryProxyId].userData)->fixture;
    const auto& filter = source->GetFilterData();
    int32 local[64];""",
    )
    query = replace(
        query,
        "bool proceed = callback->QueryCallback(nodeId);",
        """auto* other = static_cast<b2FixtureProxy*>(node->userData)->fixture;
                if (other->GetBody() == source->GetBody() ||
                    !b2ContactFilter::ShouldCollide(&filter, &other->GetFilterData()))
                    continue;
                bool proceed = callback->QueryCallback(nodeId);""",
    )
    # O mesmo proxy pode ter entrado na fila varias vezes. IDs maiores
    # continuam pelo caminho completo. O cliente recebe cada par uma vez.
    pairs = replace(
        pairs,
        "m_pairCount = 0;",
        """m_pairCount = 0;
    uint32 visited[32] = {};""",
    )
    pairs = replace(
        pairs,
        "const b2AABB& fatAABB =",
        """if (uint32(m_queryProxyId) < 1024) {
            auto& word = visited[m_queryProxyId >> 5];
            const uint32 bit = 1u << (m_queryProxyId & 31);
            if (word & bit)
                continue;
            word |= bit;
        }
        const b2AABB& fatAABB =""",
    )
    return query, pairs


def indexed_rays(ray):
    # O chamador ja verificou se a arvore esta vazia. Ignore um ramo
    # somente se o filtro rejeitaria todos os seus descendentes.
    ray = replace(
        ray,
        "int32 local[64];",
        """const auto branches = ray_index::lookup(callback->callback, m_nodes, m_root, m_nodeCapacity);
    int32 local[64];""",
    )
    ray = replace(
        ray,
        "const b2TreeNode* node =",
        """if (branches.links && branches.links[nodeId] >= 0) {
#ifdef HYPER_VALIDATE_INDEX
            ray_index::checkJump(m_nodes, nodeId, branches.links[nodeId]);
#endif
            nodeId = branches.links[nodeId];
        } else if (branches.categories && !(branches.categories[nodeId] & branches.mask)) {
#ifdef HYPER_VALIDATE_INDEX
            ray_index::check(m_nodes, nodeId);
#endif
            continue;
        }
        const b2TreeNode* node =""",
    )
    return replace(
        ray,
        "b2RayCastInput subInput;",
        """if (branches.links && !ray_index::passesParents(m_nodes, branches.links, nodeId, p1, v, abs_v))
                continue;
            b2RayCastInput subInput;""",
    )


def invalidate_at(method):
    marker = method + "\n{"
    return marker, marker + "\n    ray_index::invalidate();"


def edits(src, early=True, index=True):
    folder = src / "3rdparty/Box2D/Collision"
    tree = (folder / "b2DynamicTree.h").read_text()
    broad = (folder / "b2BroadPhase.h").read_text()
    ray = traversal(tree, "RayCast", "b2WorldRayCastWrapper", "segmentAABB")
    query = traversal(tree, "Query", "b2BroadPhase", "aabb")
    pairs = specialize(broad, "void b2BroadPhase::UpdatePairs(", "b2ContactManager")
    pairs = replace(
        pairs,
        "m_pairCount, b2PairLessThan);",
        "m_pairCount, [](const b2Pair& a, const b2Pair& b) { return b2PairLessThan(a, b); });",
    )
    if early:
        query, pairs = filter_pairs(query, pairs)
    cast = "void b2World::RayCast("
    find = "void b2ContactManager::FindNewContacts()"
    result = {CONTACTS: [(find, query + "\n\n" + pairs + "\n\n" + find)]}
    if index:
        ray = '#include "ray_branches.hpp"\n' + indexed_rays(ray)
        # A atribuicao destroi a arvore anterior. O deslocamento de uma
        # caixa so altera os filhos quando remove e reinsere a folha.
        result[TREE] = [
            invalidate_at("b2DynamicTree::" + name)
            for name in (
                "~b2DynamicTree()",
                "InsertLeaf(int32 leaf)",
                "RemoveLeaf(int32 leaf)",
                "RebuildBottomUp()",
            )
        ]
        result[FIXTURE] = [
            invalidate_at("b2Fixture::SetFilterData(const b2Filter& filter)")
        ]
        invoke = "b2world->RayCast(&callback,"
        result[RAYS] = [
            (invoke, "ray_index::Scope scope(&callback, filter);\n\t" + invoke)
        ]
    result[WORLD] = [(cast, ray + "\n\n" + cast)]
    return result
