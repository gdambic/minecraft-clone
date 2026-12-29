// Vlastiti paket: obfuscirane klase jara su u bezimenom paketu i potpisane su
package mcdump;

import java.io.BufferedReader;
import java.io.PrintWriter;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.Collection;
import java.util.HashMap;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Optional;
import java.util.Map;
import java.util.TreeMap;

/**
 * Pokrene Minecraftov kod (klijentski jar + biblioteke na classpathu) i iz
 * registra blokova i predmeta ispise ono sto u jaru nije u podacima nego u
 * kodu: cvrstocu, zvuk, razinu svjetla, obrise i koliziju po stanju bloka.
 *
 * Jar je obfusciran, pa se sve klase i metode dohvacaju refleksijom preko
 * Mojangovih mappingsa (client.txt). Program zato nema ovisnosti pri prevodenju.
 *
 *   java -cp <jar;biblioteke;.> mcdump.BlockDump <client.txt> <izlaz.json>
 *
 * Pokrece ga Scripts/minecraft_data.py.
 */
public class BlockDump
{
	// ---- mappings ---------------------------------------------------------

	static final Map<String, String> classToObf = new HashMap<>();
	static final Map<String, String> obfToClass = new HashMap<>();
	/** "klasa#ime(tipovi)" -> obfuscirano ime metode; "klasa#ime" -> obfuscirano ime polja */
	static final Map<String, String> members = new HashMap<>();
	/** "obfKlasa#obfPolje" -> pravo ime polja */
	static final Map<String, String> fieldNames = new HashMap<>();

	static void loadMappings(String path) throws Exception
	{
		String current = null;
		try (BufferedReader reader = Files.newBufferedReader(Paths.get(path), StandardCharsets.UTF_8))
		{
			String line;
			while ((line = reader.readLine()) != null)
			{
				if (line.startsWith("#") || line.isEmpty())
				{
					continue;
				}
				if (!line.startsWith(" "))
				{
					String[] parts = line.substring(0, line.length() - 1).split(" -> ");
					current = parts[0];
					classToObf.put(parts[0], parts[1]);
					obfToClass.put(parts[1], parts[0]);
					continue;
				}
				String[] parts = line.trim().split(" -> ");
				String left = parts[0];
				int paren = left.indexOf('(');
				if (paren < 0)
				{
					String name = left.substring(left.lastIndexOf(' ') + 1);
					members.put(current + "#" + name, parts[1]);
					fieldNames.put(classToObf.get(current) + "#" + parts[1], name);
				}
				else
				{
					String name = left.substring(left.lastIndexOf(' ', paren) + 1, paren);
					String args = left.substring(paren + 1, left.indexOf(')', paren));
					members.put(current + "#" + name + "(" + args + ")", parts[1]);
				}
			}
		}
	}

	static Class<?> cls(String name) throws Exception
	{
		switch (name)
		{
		case "int": return int.class;
		case "boolean": return boolean.class;
		case "float": return float.class;
		case "double": return double.class;
		case "long": return long.class;
		default: break;
		}
		String obf = classToObf.get(name);
		return Class.forName(obf != null ? obf : name);
	}

	static Method method(String owner, String name, String... argTypes) throws Exception
	{
		String key = owner + "#" + name + "(" + String.join(",", argTypes) + ")";
		String obf = members.get(key);
		if (obf == null)
		{
			throw new IllegalStateException("Metoda nije u mappingsima: " + key);
		}
		Class<?>[] args = new Class<?>[argTypes.length];
		for (int i = 0; i < argTypes.length; ++i)
		{
			args[i] = cls(argTypes[i]);
		}
		Method result = cls(owner).getDeclaredMethod(obf, args);
		result.setAccessible(true);
		return result;
	}

	static Field field(String owner, String name) throws Exception
	{
		String obf = members.get(owner + "#" + name);
		if (obf == null)
		{
			throw new IllegalStateException("Polje nije u mappingsima: " + owner + "#" + name);
		}
		Field result = cls(owner).getDeclaredField(obf);
		result.setAccessible(true);
		return result;
	}

	/** Lanac klasa objekta s pravim imenima, do (ukljucivo) zadane korijenske klase. */
	static List<String> classChain(Object object, String root)
	{
		List<String> chain = new ArrayList<>();
		for (Class<?> c = object.getClass(); c != null; c = c.getSuperclass())
		{
			String name = obfToClass.get(c.getName());
			if (name == null)
			{
				continue;
			}
			chain.add(name.substring(name.lastIndexOf('.') + 1));
			if (name.equals(root))
			{
				break;
			}
		}
		return chain;
	}

	// ---- JSON -------------------------------------------------------------

	/** ModelPart kao JSON: pose [x, y, z, xRot, yRot, zRot], kutije s poligonima (normala, vrhovi x y z u v), djeca */
	static String modelPart(Object part) throws Exception
	{
		String owner = "net.minecraft.client.model.geom.ModelPart";
		StringBuilder b = new StringBuilder("{\"pose\":[");
		String[] pose = { "x", "y", "z", "xRot", "yRot", "zRot" };
		for (int i = 0; i < pose.length; ++i)
		{
			b.append(i == 0 ? "" : ",").append(number(field(owner, pose[i]).getFloat(part)));
		}
		b.append("],\"cubes\":[");
		boolean firstCube = true;
		for (Object cube : (List<?>) field(owner, "cubes").get(part))
		{
			b.append(firstCube ? "" : ",").append("[");
			firstCube = false;
			boolean firstPolygon = true;
			for (Object polygon : (Object[]) field(owner + "$Cube", "polygons").get(cube))
			{
				b.append(firstPolygon ? "" : ",").append("{\"normal\":");
				firstPolygon = false;
				Object normal = field(owner + "$Polygon", "normal").get(polygon);
				b.append("[").append(number((Float) normal.getClass().getMethod("x").invoke(normal))).append(",")
					.append(number((Float) normal.getClass().getMethod("y").invoke(normal))).append(",")
					.append(number((Float) normal.getClass().getMethod("z").invoke(normal))).append("],\"vertices\":[");
				boolean firstVertex = true;
				for (Object vertex : (Object[]) field(owner + "$Polygon", "vertices").get(polygon))
				{
					b.append(firstVertex ? "[" : ",[");
					firstVertex = false;
					String[] v = { "x", "y", "z", "u", "v" };
					for (int i = 0; i < v.length; ++i)
					{
						b.append(i == 0 ? "" : ",").append(number(field(owner + "$Vertex", v[i]).getFloat(vertex)));
					}
					b.append("]");
				}
				b.append("]}");
			}
			b.append("]");
		}
		b.append("],\"children\":{");
		boolean firstChild = true;
		for (Map.Entry<?, ?> child : ((Map<?, ?>) field(owner, "children").get(part)).entrySet())
		{
			b.append(firstChild ? "" : ",").append(quote(child.getKey())).append(":").append(modelPart(child.getValue()));
			firstChild = false;
		}
		return b.append("}}").toString();
	}

	static String quote(Object value)
	{
		return "\"" + String.valueOf(value).replace("\\", "\\\\").replace("\"", "\\\"") + "\"";
	}

	static String number(double value)
	{
		if (value == Math.rint(value) && Math.abs(value) < 1e9)
		{
			return Long.toString((long) value);
		}
		if (Math.abs(value) >= 1e9)
		{
			// Float.MAX_VALUE (brzina maca na bambusu): Math.round bi ga srezao na Long.MAX_VALUE
			return Double.toString(value);
		}
		return Double.toString(Math.round(value * 1e6) / 1e6);
	}

	static String strings(Collection<?> values)
	{
		StringBuilder out = new StringBuilder("[");
		for (Object value : values)
		{
			if (out.length() > 1)
			{
				out.append(",");
			}
			out.append(quote(value));
		}
		return out.append("]").toString();
	}

	// ---- Minecraft --------------------------------------------------------

	static final String BLOCK = "net.minecraft.world.level.block.Block";
	static final String BEHAVIOUR = "net.minecraft.world.level.block.state.BlockBehaviour";
	static final String STATE_BASE = BEHAVIOUR + "$BlockStateBase";
	static final String GETTER = "net.minecraft.world.level.BlockGetter";
	static final String POS = "net.minecraft.core.BlockPos";
	static final String PROPERTY = "net.minecraft.world.level.block.state.properties.Property";
	static final String ITEM = "net.minecraft.world.item.Item";

	static Method toAabbs;
	static Field[] aabbFields;

	/** Obris kao popis kutija u pikselima bloka (0..16), Minecraftove osi. */
	static String boxes(Object shape) throws Exception
	{
		StringBuilder out = new StringBuilder("[");
		for (Object box : (List<?>) toAabbs.invoke(shape))
		{
			if (out.length() > 1)
			{
				out.append(",");
			}
			out.append("[");
			for (int i = 0; i < 6; ++i)
			{
				out.append(i > 0 ? "," : "").append(number(aabbFields[i].getDouble(box) * 16.0));
			}
			out.append("]");
		}
		return out.append("]").toString();
	}

	public static void main(String[] argv) throws Exception
	{
		loadMappings(argv[0]);

		method("net.minecraft.SharedConstants", "tryDetectVersion").invoke(null);
		method("net.minecraft.server.Bootstrap", "bootStrap").invoke(null);

		Object blockRegistry = field("net.minecraft.core.registries.BuiltInRegistries", "BLOCK").get(null);
		Object itemRegistry = field("net.minecraft.core.registries.BuiltInRegistries", "ITEM").get(null);
		Method getKey = method("net.minecraft.core.Registry", "getKey", "java.lang.Object");

		Object emptyGetter = field("net.minecraft.world.level.EmptyBlockGetter", "INSTANCE").get(null);
		Object zeroPos = field(POS, "ZERO").get(null);
		Object[] directions = cls("net.minecraft.core.Direction").getEnumConstants();

		Method getStateDefinition = method(BLOCK, "getStateDefinition");
		Method defaultBlockState = method(BLOCK, "defaultBlockState");
		Method getPossibleStates = method("net.minecraft.world.level.block.state.StateDefinition", "getPossibleStates");
		Method getProperties = method("net.minecraft.world.level.block.state.StateDefinition", "getProperties");
		Method propertyName = method(PROPERTY, "getName");
		Method propertyValues = method(PROPERTY, "getPossibleValues");
		Method valueName = method(PROPERTY, "getName", "java.lang.Comparable");
		Method getValue = method("net.minecraft.world.level.block.state.StateHolder", "getValue", PROPERTY);

		Method defaultDestroyTime = method(BEHAVIOUR, "defaultDestroyTime");
		Method asItem = method(BEHAVIOUR, "asItem");
		Method getLootTable = method(BEHAVIOUR, "getLootTable");
		Field explosionResistance = field(BEHAVIOUR, "explosionResistance");
		Field hasCollision = field(BEHAVIOUR, "hasCollision");
		Field soundType = field(BEHAVIOUR, "soundType");
		Field friction = field(BEHAVIOUR, "friction");
		Field speedFactor = field(BEHAVIOUR, "speedFactor");
		Field jumpFactor = field(BEHAVIOUR, "jumpFactor");

		Method getLightEmission = method(STATE_BASE, "getLightEmission");
		Method getLightBlock = method(STATE_BASE, "getLightBlock");
		Method canOcclude = method(STATE_BASE, "canOcclude");
		Method isSolidRender = method(STATE_BASE, "isSolidRender");
		Method canBeReplaced = method(STATE_BASE, "canBeReplaced");
		Method isAir = method(STATE_BASE, "isAir");
		Method liquid = method(STATE_BASE, "liquid");
		Method isSolid = method(STATE_BASE, "isSolid");
		Method isRedstoneConductor = method(STATE_BASE, "isRedstoneConductor", GETTER, POS);
		Method ignitedByLava = method(STATE_BASE, "ignitedByLava");
		Method requiresTool = method(STATE_BASE, "requiresCorrectToolForDrops");
		Method randomlyTicking = method(STATE_BASE, "isRandomlyTicking");
		Method getShape = method(STATE_BASE, "getShape", GETTER, POS);
		Method getCollisionShape = method(STATE_BASE, "getCollisionShape", GETTER, POS);
		Method isFaceSturdy = method(STATE_BASE, "isFaceSturdy", GETTER, POS, "net.minecraft.core.Direction");
		// Nasumicni pomak modela biljke po polozaju (BlockBehaviour.OffsetType, Properties.offsetType)
		Method hasOffsetFunction = method(STATE_BASE, "hasOffsetFunction");
		Method getOffset = method(STATE_BASE, "getOffset", POS);
		Method maxHorizontalOffset = method(BEHAVIOUR, "getMaxHorizontalOffset");
		Method maxVerticalOffset = method(BEHAVIOUR, "getMaxVerticalOffset");
		Method moveShape = method("net.minecraft.world.phys.shapes.VoxelShape", "move", "net.minecraft.world.phys.Vec3");
		Method reverseVec = method("net.minecraft.world.phys.Vec3", "reverse");
		Field vecY = field("net.minecraft.world.phys.Vec3", "y");
		// Polozaj na kojem je pomak drukciji nego u ishodistu: obris koji se tamo promijeni prati pomak
		Object otherPos = cls(POS).getConstructor(int.class, int.class, int.class).newInstance(5, 0, 11);
		Method isFaceSupporting = method(STATE_BASE, "isFaceSturdy", GETTER, POS, "net.minecraft.core.Direction",
			"net.minecraft.world.level.block.SupportType");
		Object supportCenter = field("net.minecraft.world.level.block.SupportType", "CENTER").get(null);

		toAabbs = method("net.minecraft.world.phys.shapes.VoxelShape", "toAabbs");
		aabbFields = new Field[6];
		String[] aabbNames = { "minX", "minY", "minZ", "maxX", "maxY", "maxZ" };
		for (int i = 0; i < 6; ++i)
		{
			aabbFields[i] = field("net.minecraft.world.phys.AABB", aabbNames[i]);
		}

		// Zvuk bloka je objekt bez imena; ime mu je ime statickog polja u SoundType
		Map<Object, String> soundNames = new IdentityHashMap<>();
		Class<?> soundClass = cls("net.minecraft.world.level.block.SoundType");
		for (Field f : soundClass.getDeclaredFields())
		{
			if (Modifier.isStatic(f.getModifiers()) && f.getType() == soundClass)
			{
				f.setAccessible(true);
				soundNames.put(f.get(null), fieldNames.get(soundClass.getName() + "#" + f.getName()));
			}
		}

		// Podaci pojedinih klasa blokova koji nisu u stanju ni u svojstvima
		Class<?> buttonClass = cls("net.minecraft.world.level.block.ButtonBlock");
		Field ticksToStayPressed = field("net.minecraft.world.level.block.ButtonBlock", "ticksToStayPressed");
		// Tegla: blok biljke koju drzi (FlowerPotBlock.potted; zrak = prazna tegla)
		Class<?> flowerPotClass = cls("net.minecraft.world.level.block.FlowerPotBlock");
		Field potted = field("net.minecraft.world.level.block.FlowerPotBlock", "potted");
		// Kompostiste: vjerojatnost da predmet podigne razinu (ComposterBlock.COMPOSTABLES, puni ga Bootstrap)
		Map<?, ?> compostables = (Map<?, ?>) field("net.minecraft.world.level.block.ComposterBlock", "COMPOSTABLES").get(null);
		// Bakar: sljedeci stupanj oksidacije (WeatheringCopper.NEXT_BY_BLOCK), stupanj i faktor vjerojatnosti
		// (ChangeOverTimeBlock.getAge, getChanceModifier) i inacica s voskom (HoneycombItem.WAXABLES)
		Map<?, ?> weatheringNext = (Map<?, ?>) ((java.util.function.Supplier<?>) field("net.minecraft.world.level.block.WeatheringCopper", "NEXT_BY_BLOCK").get(null)).get();
		Map<?, ?> waxables = (Map<?, ?>) ((java.util.function.Supplier<?>) field("net.minecraft.world.item.HoneycombItem", "WAXABLES").get(null)).get();
		Class<?> changeOverTimeClass = cls("net.minecraft.world.level.block.ChangeOverTimeBlock");
		// Baklja: cestica plamena (TorchBlock.flameParticle); skrinja: zvuk otvaranja i zatvaranja (ChestBlock.openSound, closeSound)
		Class<?> torchClass = cls("net.minecraft.world.level.block.TorchBlock");
		Field flameParticle = field("net.minecraft.world.level.block.TorchBlock", "flameParticle");
		Object particleRegistry = field("net.minecraft.core.registries.BuiltInRegistries", "PARTICLE_TYPE").get(null);
		Class<?> chestClass = cls("net.minecraft.world.level.block.ChestBlock");
		Field chestOpenSound = field("net.minecraft.world.level.block.ChestBlock", "openSound");
		Field chestCloseSound = field("net.minecraft.world.level.block.ChestBlock", "closeSound");
		Method changeAge = method("net.minecraft.world.level.block.ChangeOverTimeBlock", "getAge");
		Method changeChance = method("net.minecraft.world.level.block.ChangeOverTimeBlock", "getChanceModifier");

		// Vrata, poklopac i gumb nose BlockSetType (zvukovi, otvara li ga ruka), vrata ograde WoodType
		Class<?> setTypeClass = cls("net.minecraft.world.level.block.state.properties.BlockSetType");
		Class<?> woodTypeClass = cls("net.minecraft.world.level.block.state.properties.WoodType");
		String[] setSounds = { "doorOpen", "doorClose", "trapdoorOpen", "trapdoorClose", "buttonClickOn", "buttonClickOff" };
		String[] woodSounds = { "fenceGateOpen", "fenceGateClose" };
		String setTypeOwner = "net.minecraft.world.level.block.state.properties.BlockSetType";
		String woodTypeOwner = "net.minecraft.world.level.block.state.properties.WoodType";
		Field setTypeOpenByHand = field(setTypeOwner, "canOpenByHand");
		Field soundEventLocation = field("net.minecraft.sounds.SoundEvent", "location");

		Method maxStack = method(ITEM, "getDefaultMaxStackSize");
		// Ploca za gramofon: pjesma iz komponente JUKEBOX_PLAYABLE (JukeboxPlayable.song -> EitherHolder.key)
		Method itemComponents = method(ITEM, "components");
		Method componentGet = method("net.minecraft.core.component.DataComponentGetter", "get", "net.minecraft.core.component.DataComponentType");
		Object jukeboxPlayable = field("net.minecraft.core.component.DataComponents", "JUKEBOX_PLAYABLE").get(null);
		Field playableSong = field("net.minecraft.world.item.JukeboxPlayable", "song");
		Method eitherKey = method("net.minecraft.world.item.EitherHolder", "key");
		Method keyIdentifier = method("net.minecraft.resources.ResourceKey", "identifier");
		Class<?> blockItemClass = cls("net.minecraft.world.item.BlockItem");
		Method blockItemBlock = method("net.minecraft.world.item.BlockItem", "getBlock");
		Class<?> wallItemClass = cls("net.minecraft.world.item.StandingAndWallBlockItem");
		Field wallBlock = field("net.minecraft.world.item.StandingAndWallBlockItem", "wallBlock");
		// Jaje za stvaranje (SpawnEggItem): vrsta iz komponente ENTITY_DATA (TypedEntityData.type), njezine dimenzije
		// (EntityType.getWidth/getHeight, kutija stvaranja i brojanje oko stvaratelja) i kategorija (MobCategory)
		Object entityRegistry = field("net.minecraft.core.registries.BuiltInRegistries", "ENTITY_TYPE").get(null);
		Object entityData = field("net.minecraft.core.component.DataComponents", "ENTITY_DATA").get(null);
		Method typedEntityType = method("net.minecraft.world.item.component.TypedEntityData", "type");
		Method entityWidth = method("net.minecraft.world.entity.EntityType", "getWidth");
		Method entityHeight = method("net.minecraft.world.entity.EntityType", "getHeight");
		Method entityCategory = method("net.minecraft.world.entity.EntityType", "getCategory");
		Method categoryName = method("net.minecraft.world.entity.MobCategory", "getName");
		Method categoryFriendly = method("net.minecraft.world.entity.MobCategory", "isFriendly");
		// Alat (komponenta TOOL): pravila po skupu blokova (oznaka ili popis) s brzinom i pravom na plijen, brzina
		// izvan pravila; oruzje (WEAPON) i modifikatori atributa (ATTRIBUTE_MODIFIERS: steta i brzina napada)
		String components = "net.minecraft.core.component.DataComponents";
		Object toolComponent = field(components, "TOOL").get(null);
		Method toolRules = method("net.minecraft.world.item.component.Tool", "rules");
		Method toolDefaultSpeed = method("net.minecraft.world.item.component.Tool", "defaultMiningSpeed");
		Method toolDamagePerBlock = method("net.minecraft.world.item.component.Tool", "damagePerBlock");
		Method ruleBlocks = method("net.minecraft.world.item.component.Tool$Rule", "blocks");
		Method ruleSpeed = method("net.minecraft.world.item.component.Tool$Rule", "speed");
		Method ruleCorrect = method("net.minecraft.world.item.component.Tool$Rule", "correctForDrops");
		Method holderSetKey = method("net.minecraft.core.HolderSet", "unwrapKey");
		Method holderSetStream = method("net.minecraft.core.HolderSet", "stream");
		Method holderValue = method("net.minecraft.core.Holder", "value");
		Method holderKey = method("net.minecraft.core.Holder", "unwrapKey");
		Method tagLocation = method("net.minecraft.tags.TagKey", "location");
		Object weaponComponent = field(components, "WEAPON").get(null);
		Method weaponDamage = method("net.minecraft.world.item.component.Weapon", "itemDamagePerAttack");
		Method weaponDisable = method("net.minecraft.world.item.component.Weapon", "disableBlockingForSeconds");
		Object attributesComponent = field(components, "ATTRIBUTE_MODIFIERS").get(null);
		Method attributeEntries = method("net.minecraft.world.item.component.ItemAttributeModifiers", "modifiers");
		Method entryAttribute = method("net.minecraft.world.item.component.ItemAttributeModifiers$Entry", "attribute");
		Method entryModifier = method("net.minecraft.world.item.component.ItemAttributeModifiers$Entry", "modifier");
		Method entrySlot = method("net.minecraft.world.item.component.ItemAttributeModifiers$Entry", "slot");
		Method modifierAmount = method("net.minecraft.world.entity.ai.attributes.AttributeModifier", "amount");
		Method modifierOperation = method("net.minecraft.world.entity.ai.attributes.AttributeModifier", "operation");
		Field operationName = field("net.minecraft.world.entity.ai.attributes.AttributeModifier$Operation", "name");
		Method slotName = method("net.minecraft.world.entity.EquipmentSlotGroup", "getSerializedName");

		try (PrintWriter out = new PrintWriter(Files.newBufferedWriter(Paths.get(argv[1]), StandardCharsets.UTF_8)))
		{
			out.println("{\"blocks\":{");
			boolean firstBlock = true;
			for (Object block : (Iterable<?>) blockRegistry)
			{
				String id = getKey.invoke(blockRegistry, block).toString();
				out.print(firstBlock ? "" : ",\n");
				firstBlock = false;

				out.print(quote(id) + ":{");
				out.print("\"class\":" + strings(classChain(block, BLOCK)));
				out.print(",\"hardness\":" + number((Float) defaultDestroyTime.invoke(block)));
				out.print(",\"resistance\":" + number(explosionResistance.getFloat(block)));
				out.print(",\"hasCollision\":" + hasCollision.getBoolean(block));
				out.print(",\"sound\":" + quote(soundNames.get(soundType.get(block))));
				out.print(",\"friction\":" + number(friction.getFloat(block)));
				out.print(",\"speedFactor\":" + number(speedFactor.getFloat(block)));
				out.print(",\"jumpFactor\":" + number(jumpFactor.getFloat(block)));
				out.print(",\"item\":" + quote(getKey.invoke(itemRegistry, asItem.invoke(block))));
				// Tablica plijena: ResourceKey[minecraft:loot_table / minecraft:blocks/torch]; prazno = blok ne ispusta nista
				Optional<?> lootTable = (Optional<?>) getLootTable.invoke(block);
				if (lootTable.isPresent())
				{
					String key = lootTable.get().toString();
					out.print(",\"lootTable\":" + quote(key.substring(key.indexOf(" / ") + 3, key.length() - 1)));
				}
				if (buttonClass.isInstance(block))
				{
					out.print(",\"ticksToStayPressed\":" + ticksToStayPressed.getInt(block));
				}
				if (flowerPotClass.isInstance(block))
				{
					out.print(",\"potted\":" + quote(getKey.invoke(blockRegistry, potted.get(block))));
				}
				if (changeOverTimeClass.isInstance(block))
				{
					Enum<?> age = (Enum<?>) changeAge.invoke(block);
					out.print(",\"weathering\":{\"age\":" + age.ordinal() + ",\"enum\":" + quote(obfToClass.getOrDefault(age.getDeclaringClass().getName(), age.getDeclaringClass().getName()))
						+ ",\"chance\":" + number((Float) changeChance.invoke(block)));
					if (weatheringNext.containsKey(block))
					{
						out.print(",\"next\":" + quote(getKey.invoke(blockRegistry, weatheringNext.get(block))));
					}
					out.print("}");
				}
				if (torchClass.isInstance(block))
				{
					out.print(",\"flameParticle\":" + quote(getKey.invoke(particleRegistry, flameParticle.get(block))));
				}
				if (chestClass.isInstance(block))
				{
					out.print(",\"chestSounds\":[" + quote(soundEventLocation.get(chestOpenSound.get(block)).toString()) + ","
						+ quote(soundEventLocation.get(chestCloseSound.get(block)).toString()) + "]");
				}
				if (waxables.containsKey(block))
				{
					out.print(",\"waxed\":" + quote(getKey.invoke(blockRegistry, waxables.get(block))));
				}
				// Polje tipa BlockSetType ili WoodType u lancu klasa bloka
				for (Class<?> c = block.getClass(); c != null; c = c.getSuperclass())
				{
					for (Field f : c.getDeclaredFields())
					{
						if (Modifier.isStatic(f.getModifiers()) || (f.getType() != setTypeClass && f.getType() != woodTypeClass))
						{
							continue;
						}
						f.setAccessible(true);
						Object value = f.get(block);
						boolean isSet = f.getType() == setTypeClass;
						String owner = isSet ? setTypeOwner : woodTypeOwner;
						out.print(isSet ? ",\"setType\":{" : ",\"woodType\":{");
						out.print("\"name\":" + quote(field(owner, "name").get(value)));
						if (isSet)
						{
							out.print(",\"canOpenByHand\":" + setTypeOpenByHand.getBoolean(value));
						}
						for (String event : isSet ? setSounds : woodSounds)
						{
							Object sound = field(owner, event).get(value);
							out.print(",\"" + event + "\":" + quote(soundEventLocation.get(sound).toString()));
						}
						out.print("}");
					}
				}

				// Pomak u ishodistu je najveci negativan (Mth.getSeed(0, 0, 0) = 0): x i z = -maxHorizontalOffset,
				// y = -maxVerticalOffset kad je vrsta XYZ. Obris koji prati pomak (cvijet) ispisuje se bez njega.
				Object defaultForOffset = defaultBlockState.invoke(block);
				boolean hasOffset = (Boolean) hasOffsetFunction.invoke(defaultForOffset);
				boolean shapeOffset = false;
				if (hasOffset)
				{
					Object zeroOffset = getOffset.invoke(defaultForOffset, zeroPos);
					String type = vecY.getDouble(zeroOffset) != 0.0 ? "XYZ" : "XZ";
					// Pomak na nekoliko polozaja (x, z), za provjeru formule u igri
					StringBuilder samples = new StringBuilder();
					for (int[] at : new int[][] { { 5, 11 }, { -7, 3 }, { 123, -456 }, { -1000, -1 } })
					{
						Object vec = getOffset.invoke(defaultForOffset,
							cls(POS).getConstructor(int.class, int.class, int.class).newInstance(at[0], 64, at[1]));
						samples.append(samples.length() > 0 ? "," : "").append("[" + at[0] + "," + at[1] + ","
							+ number(field("net.minecraft.world.phys.Vec3", "x").getDouble(vec) * 16.0) + ","
							+ number(vecY.getDouble(vec) * 16.0) + "," + number(field("net.minecraft.world.phys.Vec3", "z").getDouble(vec) * 16.0) + "]");
					}
					out.print(",\"offset\":{\"type\":" + quote(type) + ",\"maxHorizontal\":" + number((Float) maxHorizontalOffset.invoke(block))
						+ ",\"maxVertical\":" + number((Float) maxVerticalOffset.invoke(block)) + ",\"samples\":[" + samples + "]}");
					try
					{
						shapeOffset = !boxes(getShape.invoke(defaultForOffset, emptyGetter, zeroPos))
							.equals(boxes(getShape.invoke(defaultForOffset, emptyGetter, otherPos)));
					}
					catch (Exception e)
					{
						shapeOffset = false;
					}
					if (shapeOffset)
					{
						out.print(",\"shapeOffset\":true");
					}
				}

				Object definition = getStateDefinition.invoke(block);
				Collection<?> properties = (Collection<?>) getProperties.invoke(definition);
				out.print(",\"properties\":{");
				boolean firstProperty = true;
				for (Object property : properties)
				{
					List<String> names = new ArrayList<>();
					for (Object value : (List<?>) propertyValues.invoke(property))
					{
						names.add((String) valueName.invoke(property, value));
					}
					out.print((firstProperty ? "" : ",") + quote(propertyName.invoke(property)) + ":" + strings(names));
					firstProperty = false;
				}
				out.print("}");

				Object defaultState = defaultBlockState.invoke(block);
				out.print(",\"states\":[");
				boolean firstState = true;
				for (Object state : (List<?>) getPossibleStates.invoke(definition))
				{
					StringBuilder key = new StringBuilder();
					for (Object property : properties)
					{
						key.append(key.length() > 0 ? "," : "").append(propertyName.invoke(property)).append("=")
							.append(valueName.invoke(property, getValue.invoke(state, property)));
					}
					out.print((firstState ? "" : ",") + "\n{\"state\":" + quote(key));
					firstState = false;
					if (state == defaultState)
					{
						out.print(",\"default\":true");
					}
					out.print(",\"light\":" + getLightEmission.invoke(state));
					out.print(",\"lightBlock\":" + getLightBlock.invoke(state));
					out.print(",\"occlude\":" + canOcclude.invoke(state));
					out.print(",\"solidRender\":" + isSolidRender.invoke(state));
					out.print(",\"replaceable\":" + canBeReplaced.invoke(state));
					out.print(",\"air\":" + isAir.invoke(state));
					out.print(",\"liquid\":" + liquid.invoke(state));
					// Zastarjela "cvrsta tvar" (legacySolid): oslonac stojeceg i zidnog znaka
					out.print(",\"solid\":" + isSolid.invoke(state));
					out.print(",\"ignitedByLava\":" + ignitedByLava.invoke(state));
					out.print(",\"requiresTool\":" + requiresTool.invoke(state));
					out.print(",\"randomTicks\":" + randomlyTicking.invoke(state));
					try
					{
						Object shape = getShape.invoke(state, emptyGetter, zeroPos);
						if (shapeOffset)
						{
							shape = moveShape.invoke(shape, reverseVec.invoke(getOffset.invoke(state, zeroPos)));
						}
						out.print(",\"shape\":" + boxes(shape));
						out.print(",\"collision\":" + boxes(getCollisionShape.invoke(state, emptyGetter, zeroPos)));
						// Vodic redstonea (Properties.isRedstoneConductor): skrinja se ne otvara ispod takvog bloka
						out.print(",\"conductor\":" + isRedstoneConductor.invoke(state, emptyGetter, zeroPos));
						// Redom down, up, north, south, west, east
						StringBuilder sturdy = new StringBuilder();
						for (Object direction : directions)
						{
							sturdy.append((Boolean) isFaceSturdy.invoke(state, emptyGetter, zeroPos, direction) ? "1" : "0");
						}
						out.print(",\"sturdy\":" + quote(sturdy));
						// Isto za SupportType.CENTER (baklja trazi samo sredinu stranice: canSupportCenter)
						StringBuilder center = new StringBuilder();
						for (Object direction : directions)
						{
							center.append((Boolean) isFaceSupporting.invoke(state, emptyGetter, zeroPos, direction, supportCenter) ? "1" : "0");
						}
						out.print(",\"center\":" + quote(center));
					}
					catch (Exception e)
					{
						// Blok cije stanje ovisi o sadrzaju svijeta (npr. kutija koja se otvara)
						out.print(",\"shapeError\":true");
					}
					out.print("}");
				}
				out.print("]}");
			}

			// Modeli znakova iz Minecraftovog koda (SignRenderer.createSignLayer,
			// HangingSignRenderer.createHangingSignLayer): stablo dijelova s kutijama i UV-ovima
			out.println("\n},\"entityModels\":{");
			Method signLayer = method("net.minecraft.client.renderer.blockentity.SignRenderer", "createSignLayer", "boolean");
			String attachmentClass = "net.minecraft.client.renderer.blockentity.HangingSignRenderer$AttachmentType";
			Method hangingLayer = method("net.minecraft.client.renderer.blockentity.HangingSignRenderer", "createHangingSignLayer", attachmentClass);
			Method bakeRoot = method("net.minecraft.client.model.geom.builders.LayerDefinition", "bakeRoot");
			out.print("\"sign_standing\":" + modelPart(bakeRoot.invoke(signLayer.invoke(null, true))));
			out.print(",\n\"sign_wall\":" + modelPart(bakeRoot.invoke(signLayer.invoke(null, false))));
			for (String attachment : new String[] { "WALL", "CEILING", "CEILING_MIDDLE" })
			{
				Object type = field(attachmentClass, attachment).get(null);
				out.print(",\n\"hanging_" + attachment.toLowerCase() + "\":" + modelPart(bakeRoot.invoke(hangingLayer.invoke(null, type))));
			}

			// Skrinja (ChestModel): jednostruka i dvije polovice dvostruke
			String chestModel = "net.minecraft.client.model.object.chest.ChestModel";
			out.print(",\n\"chest_single\":" + modelPart(bakeRoot.invoke(method(chestModel, "createSingleBodyLayer").invoke(null))));
			out.print(",\n\"chest_left\":" + modelPart(bakeRoot.invoke(method(chestModel, "createDoubleBodyLeftLayer").invoke(null))));
			out.print(",\n\"chest_right\":" + modelPart(bakeRoot.invoke(method(chestModel, "createDoubleBodyRightLayer").invoke(null))));

			// Ukrasna posuda (DecoratedPotRenderer): vrat, gornja i donja ploha, te cetiri strane
			String potRenderer = "net.minecraft.client.renderer.blockentity.DecoratedPotRenderer";
			out.print(",\n\"decorated_pot_base\":" + modelPart(bakeRoot.invoke(method(potRenderer, "createBaseLayer").invoke(null))));
			out.print(",\n\"decorated_pot_sides\":" + modelPart(bakeRoot.invoke(method(potRenderer, "createSidesLayer").invoke(null))));

			// Zvono (BellModel): tijelo s rubom, koje se ljulja oko pomaka dijela bell_body
			out.print(",\n\"bell_body\":" + modelPart(bakeRoot.invoke(method("net.minecraft.client.model.object.bell.BellModel", "createBodyLayer").invoke(null))));

			// Glave mobova (SkullModel, LayerDefinitions): kostur i creeper samo glava (64 x 32), zombi i igrac i sesir (64 x 64)
			String skullModel = "net.minecraft.client.model.object.skull.SkullModel";
			out.print(",\n\"skull_mob\":" + modelPart(bakeRoot.invoke(method(skullModel, "createMobHeadLayer").invoke(null))));
			out.print(",\n\"skull_humanoid\":" + modelPart(bakeRoot.invoke(method(skullModel, "createHumanoidHeadLayer").invoke(null))));

			// Zvukovi bloka po SoundType: dogadaji (block.glass.break...) te glasnoca i visina
			out.println("\n},\"soundTypes\":{");
			String soundTypeClass = "net.minecraft.world.level.block.SoundType";
			String[] soundEvents = { "breakSound", "stepSound", "placeSound", "hitSound", "fallSound" };
			Field soundLocation = field("net.minecraft.sounds.SoundEvent", "location");
			Field soundVolume = field(soundTypeClass, "volume");
			Field soundPitch = field(soundTypeClass, "pitch");
			Map<String, Object> soundsByName = new TreeMap<>();
			for (Map.Entry<Object, String> entry : soundNames.entrySet())
			{
				soundsByName.put(entry.getValue(), entry.getKey());
			}
			boolean firstSound = true;
			for (Map.Entry<String, Object> entry : soundsByName.entrySet())
			{
				out.print(firstSound ? "" : ",\n");
				firstSound = false;
				Object type = entry.getValue();
				out.print(quote(entry.getKey()) + ":{\"volume\":" + number(soundVolume.getFloat(type))
					+ ",\"pitch\":" + number(soundPitch.getFloat(type)));
				for (String event : soundEvents)
				{
					Object sound = field(soundTypeClass, event).get(type);
					out.print(",\"" + event.replace("Sound", "") + "\":" + quote(soundLocation.get(sound).toString()));
				}
				out.print("}");
			}

			out.println("\n},\"items\":{");
			boolean firstItem = true;
			for (Object item : (Iterable<?>) itemRegistry)
			{
				out.print(firstItem ? "" : ",\n");
				firstItem = false;
				out.print(quote(getKey.invoke(itemRegistry, item)) + ":{");
				out.print("\"class\":" + strings(classChain(item, ITEM)));
				out.print(",\"maxStack\":" + maxStack.invoke(item));
				if (blockItemClass.isInstance(item))
				{
					out.print(",\"block\":" + quote(getKey.invoke(blockRegistry, blockItemBlock.invoke(item))));
				}
				if (wallItemClass.isInstance(item))
				{
					out.print(",\"wallBlock\":" + quote(getKey.invoke(blockRegistry, wallBlock.get(item))));
				}
				Object playable = componentGet.invoke(itemComponents.invoke(item), jukeboxPlayable);
				if (playable != null)
				{
					Object songKey = ((java.util.Optional<?>) eitherKey.invoke(playableSong.get(playable))).orElseThrow();
					out.print(",\"jukeboxSong\":" + quote(keyIdentifier.invoke(songKey)));
				}
				Object spawnData = componentGet.invoke(itemComponents.invoke(item), entityData);
				if (spawnData != null)
				{
					Object entityType = typedEntityType.invoke(spawnData);
					Object category = entityCategory.invoke(entityType);
					out.print(",\"spawnEgg\":{\"entity\":" + quote(getKey.invoke(entityRegistry, entityType))
						+ ",\"width\":" + number((Float) entityWidth.invoke(entityType))
						+ ",\"height\":" + number((Float) entityHeight.invoke(entityType))
						+ ",\"category\":" + quote(categoryName.invoke(category))
						+ ",\"friendly\":" + categoryFriendly.invoke(category) + "}");
				}
				Object tool = componentGet.invoke(itemComponents.invoke(item), toolComponent);
				if (tool != null)
				{
					out.print(",\"tool\":{\"defaultMiningSpeed\":" + number((Float) toolDefaultSpeed.invoke(tool))
						+ ",\"damagePerBlock\":" + toolDamagePerBlock.invoke(tool) + ",\"rules\":[");
					boolean firstRule = true;
					for (Object rule : (List<?>) toolRules.invoke(tool))
					{
						out.print(firstRule ? "{" : ",{");
						firstRule = false;
						Object blocks = ruleBlocks.invoke(rule);
						java.util.Optional<?> tag = (java.util.Optional<?>) holderSetKey.invoke(blocks);
						if (tag.isPresent())
						{
							out.print("\"tag\":" + quote(tagLocation.invoke(tag.get())));
						}
						else
						{
							List<String> ids = new ArrayList<>();
							for (Object holder : ((java.util.stream.Stream<?>) holderSetStream.invoke(blocks)).toList())
							{
								ids.add(getKey.invoke(blockRegistry, holderValue.invoke(holder)).toString());
							}
							out.print("\"blocks\":" + strings(ids));
						}
						java.util.Optional<?> speed = (java.util.Optional<?>) ruleSpeed.invoke(rule);
						if (speed.isPresent())
						{
							out.print(",\"speed\":" + number((Float) speed.get()));
						}
						java.util.Optional<?> correct = (java.util.Optional<?>) ruleCorrect.invoke(rule);
						if (correct.isPresent())
						{
							out.print(",\"correctForDrops\":" + correct.get());
						}
						out.print("}");
					}
					out.print("]}");
				}
				Object weapon = componentGet.invoke(itemComponents.invoke(item), weaponComponent);
				if (weapon != null)
				{
					out.print(",\"weapon\":{\"itemDamagePerAttack\":" + weaponDamage.invoke(weapon)
						+ ",\"disableBlockingForSeconds\":" + number((Float) weaponDisable.invoke(weapon)) + "}");
				}
				Object attributes = componentGet.invoke(itemComponents.invoke(item), attributesComponent);
				List<?> entries = attributes != null ? (List<?>) attributeEntries.invoke(attributes) : List.of();
				if (!entries.isEmpty())
				{
					out.print(",\"attributeModifiers\":[");
					boolean firstEntry = true;
					for (Object entry : entries)
					{
						Object modifier = entryModifier.invoke(entry);
						Object attributeKey = ((java.util.Optional<?>) holderKey.invoke(entryAttribute.invoke(entry))).orElseThrow();
						out.print((firstEntry ? "" : ",") + "{\"attribute\":" + quote(keyIdentifier.invoke(attributeKey))
							+ ",\"amount\":" + number((Double) modifierAmount.invoke(modifier))
							+ ",\"operation\":" + quote(operationName.get(modifierOperation.invoke(modifier)))
							+ ",\"slot\":" + quote(slotName.invoke(entrySlot.invoke(entry))) + "}");
						firstEntry = false;
					}
					out.print("]");
				}
				if (compostables.containsKey(item))
				{
					out.print(",\"compost\":" + number(((Number) compostables.get(item)).doubleValue()));
				}
				out.print("}");
			}
			out.println("\n}}");
		}
		// Bootstrap ostavlja pozadinske niti
		System.exit(0);
	}
}
